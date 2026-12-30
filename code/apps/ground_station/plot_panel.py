# plot_panel.py
from collections import deque
import time

from PyQt5.QtCore import QTimer
from PyQt5.QtWidgets import QVBoxLayout, QWidget
from matplotlib.backends.backend_qt5agg import FigureCanvasQTAgg
from matplotlib.figure import Figure


class PlotPanel(QWidget):
    """Altitude plot panel with rate-limited redraw and optional Backup overlay."""

    WINDOW_SEC = 30         # sliding window in seconds
    REFRESH_HZ = 5          # redraw frequency

    def __init__(self, parent=None):
        super().__init__(parent)

        self._times: deque[float] = deque()
        self._alts: deque[float] = deque()
        self._bkp_times: deque[float] = deque()
        self._bkp_alts: deque[float] = deque()
        self._t_start: float | None = None
        self._last_elapsed = 0.0
        self._legend_shown = False
        self._dirty = False

        self._init_ui()

        self._timer = QTimer(self)
        self._timer.timeout.connect(self._redraw)
        self._timer.start(int(1000 / self.REFRESH_HZ))

    def _init_ui(self):
        layout = QVBoxLayout(self)

        self.figure = Figure(figsize=(5, 3))
        self.canvas = FigureCanvasQTAgg(self.figure)
        self.ax = self.figure.add_subplot(111)

        self.ax.set_title("Altitude (Main / Backup AGL)")
        self.ax.set_xlabel("Time (s)")
        self.ax.set_ylabel("Altitude (m)")
        self.ax.grid(True)

        self._line, = self.ax.plot([], [], color="cyan", linewidth=1.8, label="Main AGL")
        self._bkp_line, = self.ax.plot(
            [], [], color="orange", linestyle="--", linewidth=1.4, label="Backup AGL"
        )

        layout.addWidget(self.canvas)

    # ---------- Public API ----------

    def update_altitude(
        self,
        altitude: float | None,
        backup_altitude: float | None = None,
    ):
        """Append Main (and optional Backup peer) altitude sample."""

        now = time.monotonic()
        if altitude is None and backup_altitude is None:
            return
        if self._t_start is None:
            self._t_start = now
        t_start = self._t_start
        if altitude is not None:
            self._times.append(now)
            self._alts.append(altitude)
            self._last_elapsed = max(self._last_elapsed, now - t_start)
            self._dirty = True
        if backup_altitude is not None:
            self._bkp_times.append(now)
            self._bkp_alts.append(backup_altitude)
            self._last_elapsed = max(self._last_elapsed, now - t_start)
            self._dirty = True

    def reset(self):
        """Clear both curves on disconnect or session reset."""

        self._times.clear()
        self._alts.clear()
        self._bkp_times.clear()
        self._bkp_alts.clear()
        self._t_start = None
        self._last_elapsed = 0.0
        self._dirty = False
        self._line.set_data([], [])
        self._bkp_line.set_data([], [])
        if self._legend_shown:
            legend = self.ax.get_legend()
            if legend is not None:
                legend.remove()
            self._legend_shown = False
        self.canvas.draw_idle()

    # ---------- Internal ----------

    def _trim_window(self, times: deque[float], alts: deque[float], cutoff: float) -> None:
        while times and times[0] < cutoff:
            times.popleft()
            alts.popleft()

    def _redraw(self):
        if not self._dirty or (not self._times and not self._bkp_times):
            return
        self._dirty = False

        t_last = max(
            self._times[-1] if self._times else 0.0,
            self._bkp_times[-1] if self._bkp_times else 0.0,
        )
        cutoff = t_last - self.WINDOW_SEC
        self._trim_window(self._times, self._alts, cutoff)
        self._trim_window(self._bkp_times, self._bkp_alts, cutoff)

        t0 = self._t_start if self._t_start is not None else t_last
        self._line.set_data([t - t0 for t in self._times], list(self._alts))
        self._bkp_line.set_data([t - t0 for t in self._bkp_times], list(self._bkp_alts))

        if not self._legend_shown and (self._times or self._bkp_times):
            self.ax.legend(loc="upper left")
            self._legend_shown = True

        x_max = max(1.0, self._last_elapsed)
        x_min = max(0.0, x_max - self.WINDOW_SEC)
        self.ax.set_xlim(x_min, x_max)
        self.ax.relim()
        self.ax.autoscale_view(scalex=False, scaley=True)

        self.canvas.draw_idle()
