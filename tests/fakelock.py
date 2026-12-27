"""Announces on the session bus that the screen was locked, without locking it."""
from gi.repository import Gio, GLib

bus = Gio.bus_get_sync(Gio.BusType.SESSION)
name = "org.freedesktop.ScreenSaver"
bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
              GLib.Variant("(su)", (name, 4)), None, 0, -1, None)
bus.emit_signal(None, "/ScreenSaver", name, "ActiveChanged", GLib.Variant("(b)", (True,)))
bus.flush_sync()
