"""Stands in for Plasma's tray. Prints the menu of the first icon that
registers, or clicks the entry named on the command line."""
import sys
import dbus, dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

NAME = "org.kde.StatusNotifierWatcher"
DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
loop = GLib.MainLoop()


class Watcher(dbus.service.Object):
    @dbus.service.method(NAME, in_signature="s", sender_keyword="sender")
    def RegisterStatusNotifierItem(self, service, sender=None):
        path = service if service.startswith("/") else "/StatusNotifierItem"
        print("registered", service, flush=True)
        GLib.timeout_add(300, use_menu, sender if service.startswith("/") else service, path)

    @dbus.service.method(NAME, in_signature="s")
    def RegisterStatusNotifierHost(self, service):
        pass

    @dbus.service.signal(NAME)
    def StatusNotifierHostRegistered(self):
        pass

    @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="ss", out_signature="v")
    def Get(self, interface, name):
        return self.GetAll(interface)[name]

    @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="s", out_signature="a{sv}")
    def GetAll(self, interface):
        return {"IsStatusNotifierHostRegistered": True, "ProtocolVersion": 0,
                "RegisteredStatusNotifierItems": dbus.Array([], signature="s")}


def use_menu(service, path):
    item = dbus.Interface(bus.get_object(service, path), dbus.PROPERTIES_IFACE)
    menu = dbus.Interface(bus.get_object(service, item.Get("org.kde.StatusNotifierItem", "Menu")), "com.canonical.dbusmenu")
    menu.AboutToShow(0)
    entries = list(menu.GetLayout(0, -1, [])[1][2])
    for number, properties, children in entries: # grows: submenus come last
        entries += children
        label = str(properties.get("label", "")).replace("_", "")
        print("entry", label, int(properties.get("toggle-state", -1)), flush=True)
        if label in sys.argv[1:]:
            menu.Event(number, "clicked", dbus.String("", variant_level=1), dbus.UInt32(0))
    GLib.timeout_add(300, loop.quit)
    return False


owner = dbus.service.BusName(NAME, bus)
watcher = Watcher(bus, "/StatusNotifierWatcher")
watcher.StatusNotifierHostRegistered()
GLib.timeout_add(8000, loop.quit)
loop.run()
