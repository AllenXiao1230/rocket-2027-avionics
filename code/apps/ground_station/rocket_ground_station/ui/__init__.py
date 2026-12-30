"""Qt presentation adapters for the Rocket ground station.

Import concrete widgets from their submodules so lightweight adapters such as
``qt_serial_worker`` do not load the complete MainWindow dependency graph.
"""

from .qt_bootstrap import ensure_qt_plugin_path

ensure_qt_plugin_path()

__all__: list[str] = ["ensure_qt_plugin_path"]
