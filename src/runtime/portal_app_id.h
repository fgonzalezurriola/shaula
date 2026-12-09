#ifndef SHAULA_RUNTIME_PORTAL_APP_ID_H
#define SHAULA_RUNTIME_PORTAL_APP_ID_H

#include <gio/gio.h>

/*
 * Identifies this connection to xdg-desktop-portal as the application described
 * by shaula.desktop. GNOME rejects GlobalShortcuts without an application id,
 * and screenshot permission would otherwise belong to whichever terminal or
 * launcher started Shaula. It must run before any other portal call. Portals
 * older than 1.20 lack the interface, and a checkout may lack the desktop file;
 * both keep the previous anonymous behavior, so errors are ignored.
 */
static inline void shaula_portal_register_app_id(GDBusConnection *bus) {
  GVariant *reply = g_dbus_connection_call_sync(
      bus, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
      "org.freedesktop.host.portal.Registry", "Register",
      g_variant_new("(sa{sv})", "shaula", NULL), NULL, G_DBUS_CALL_FLAGS_NONE,
      3000, NULL, NULL);
  g_clear_pointer(&reply, g_variant_unref);
}

#endif
