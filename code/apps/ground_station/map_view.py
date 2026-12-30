# map_view.py
"""Offline 2D GPS track view (Matplotlib default) with optional WebEngine Leaflet backend.

PyQtWebEngine-Qt5 5.15.19 crashes on macOS arm64 + Python 3.14 when instantiating
QWebEngineView. Defaulting to an offline Matplotlib 2D track keeps MainWindow
stable and removes external CDN dependencies during launch operations.
Set ROCKET_FORCE_WEBENGINE=1 to opt into QWebEngineView when supported.
"""

from collections import deque
import os
import tempfile

from PyQt5.QtCore import QTimer, QUrl
from PyQt5.QtWidgets import QLabel, QVBoxLayout, QWidget


HTML_TEMPLATE = """
<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8" />
<title>Rocket GPS</title>
<link rel="stylesheet" href="https://unpkg.com/leaflet@1.9.4/dist/leaflet.css"/>
<script src="https://unpkg.com/leaflet@1.9.4/dist/leaflet.js"></script>
<style>
  html, body, #map { height: 100%; margin: 0; }
</style>
</head>
<body>
<div id="map"></div>
<script>
  var map = L.map('map').setView([25.0330, 121.5654], 12);
  L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png', {
    maxZoom: 19
  }).addTo(map);

  var marker = L.marker([25.0330, 121.5654]).addTo(map);
  var path = [];
  var polyline = L.polyline(path, {color: 'deepskyblue', weight: 3}).addTo(map);

  function updateGPS(lat, lon, zoom) {
    marker.setLatLng([lat, lon]);
    path.push([lat, lon]);
    polyline.setLatLngs(path);
    map.setView([lat, lon], zoom || 18, {animate: false});
  }

  function resetGPS() {
    path = [];
    polyline.setLatLngs(path);
    marker.setLatLng([25.0330, 121.5654]);
    map.setView([25.0330, 121.5654], 12, {animate: false});
  }
</script>
</body>
</html>
"""


def _try_load_webengine():
    if os.environ.get("ROCKET_FORCE_WEBENGINE") != "1":
        return None
    try:
        from PyQt5.QtWebEngineWidgets import QWebEngineView
    except ImportError:
        return None
    return QWebEngineView


class MapView(QWidget):
    """GPS track viewer defaulting to offline Matplotlib 2D plot."""

    MAX_POINTS = 5000
    REFRESH_HZ = 4

    def __init__(self, parent=None):
        super().__init__(parent)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)

        self._use_webengine = False
        self._page_ready = False
        self._pending_updates = []
        self._lats: deque[float] = deque(maxlen=self.MAX_POINTS)
        self._lons: deque[float] = deque(maxlen=self.MAX_POINTS)
        self._last_alt: float | None = None
        self._total_pts = 0
        self._dirty = False
        self._redraw_timer: QTimer | None = None
        self.web = None
        self._canvas = None
        self._ax = None
        self._line = None
        self._marker = None
        self._coord_label = None

        webengine_cls = _try_load_webengine()
        if webengine_cls is not None:
            self._use_webengine = True
            self.web = webengine_cls()
            layout.addWidget(self.web)
            self._html_path = os.path.join(tempfile.gettempdir(), "rocket_map.html")
            with open(self._html_path, "w", encoding="utf-8") as f:
                f.write(HTML_TEMPLATE)
            self.web.load(QUrl.fromLocalFile(self._html_path))
            self.web.loadFinished.connect(self._on_load_finished)
            return

        from matplotlib.backends.backend_qt5agg import FigureCanvasQTAgg as FigureCanvas
        from matplotlib.figure import Figure

        self._fig = Figure(figsize=(4, 3), dpi=100)
        self._fig.patch.set_facecolor("#1e2228")
        self._ax = self._fig.add_subplot(111)
        self._style_axes()
        (self._line,) = self._ax.plot([], [], color="#00bfff", linewidth=2.0, label="Track")
        (self._marker,) = self._ax.plot([], [], marker="o", color="#ff5252", markersize=7, linestyle="None", label="Current")
        self._canvas = FigureCanvas(self._fig)
        self._coord_label = QLabel("Offline GPS Track: waiting for fix...")
        self._coord_label.setStyleSheet("color: #cfd8dc; padding: 2px 6px; font-size: 11px;")
        layout.addWidget(self._canvas, 1)
        layout.addWidget(self._coord_label, 0)

        self._redraw_timer = QTimer(self)
        self._redraw_timer.setInterval(int(1000 / self.REFRESH_HZ))
        self._redraw_timer.timeout.connect(self._redraw)
        self._redraw_timer.start()

    def _style_axes(self) -> None:
        self._ax.set_facecolor("#14171c")
        self._ax.set_title("Offline GPS Track", color="#e0e0e0", fontsize=10)
        self._ax.set_xlabel("Longitude (°)", color="#b0bec5", fontsize=8)
        self._ax.set_ylabel("Latitude (°)", color="#b0bec5", fontsize=8)
        self._ax.tick_params(colors="#90a4ae", labelsize=7)
        self._ax.grid(True, color="#2e3540", linestyle="--", linewidth=0.6)
        for spine in self._ax.spines.values():
            spine.set_color("#3e4756")

    # ---------- Public API ----------

    def update_gps(self, lat: float, lon: float, alt: float, zoom: int = 16):
        """Update marker position on either the offline 2D track or Leaflet map."""

        if self._use_webengine:
            if not self._page_ready:
                self._pending_updates.append((lat, lon, zoom))
                return
            js = f"updateGPS({lat}, {lon}, {int(zoom)});"
            self.web.page().runJavaScript(js)
            return

        self._lats.append(float(lat))
        self._lons.append(float(lon))
        self._last_alt = None if alt is None else float(alt)
        self._total_pts += 1
        self._dirty = True

    def _redraw(self) -> None:
        if self._use_webengine or not self._dirty or not self._lats:
            return
        self._dirty = False

        lons = list(self._lons)
        lats = list(self._lats)
        self._line.set_data(lons, lats)
        self._marker.set_data([lons[-1]], [lats[-1]])

        min_lon, max_lon = min(lons), max(lons)
        min_lat, max_lat = min(lats), max(lats)
        pad_lon = max((max_lon - min_lon) * 0.2, 0.0005)
        pad_lat = max((max_lat - min_lat) * 0.2, 0.0005)
        self._ax.set_xlim(min_lon - pad_lon, max_lon + pad_lon)
        self._ax.set_ylim(min_lat - pad_lat, max_lat + pad_lat)

        alt_txt = "---" if self._last_alt is None else f"{self._last_alt:.1f} m"
        self._coord_label.setText(
            f"Offline GPS Track: lat={lats[-1]:.6f}, lon={lons[-1]:.6f}, alt={alt_txt} ({self._total_pts} pts)"
        )
        self._canvas.draw_idle()

    def reset_path(self):
        self._pending_updates.clear()
        if self._use_webengine:
            if not self._page_ready:
                return
            self.web.page().runJavaScript("resetGPS();")
            return

        self._lats.clear()
        self._lons.clear()
        self._last_alt = None
        self._total_pts = 0
        self._dirty = False
        self._line.set_data([], [])
        self._marker.set_data([], [])
        self._ax.set_xlim(-1, 1)
        self._ax.set_ylim(-1, 1)
        self._coord_label.setText("Offline GPS Track: waiting for fix...")
        self._canvas.draw_idle()

    # ---------- Internal ----------

    def _on_load_finished(self, ok: bool):
        self._page_ready = ok
        if not ok:
            return
        for lat, lon, zoom in self._pending_updates:
            js = f"updateGPS({lat}, {lon}, {int(zoom)});"
            self.web.page().runJavaScript(js)
        self._pending_updates.clear()
