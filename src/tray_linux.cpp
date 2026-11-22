#include "tray.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gio/gio.h>
#include <glib-unix.h>
#include <unistd.h>

#include "log.h"

struct TrayState {
    std::string title;
    GdkPixbuf * icon = nullptr;
    GMainContext * context = nullptr;
    GMainLoop * loop = nullptr;
    GDBusConnection * connection = nullptr;
    GDBusNodeInfo * info = nullptr;
    guint registration = 0;
    guint timer = 0;
    std::function<void()> on_expire;
};

namespace {

// The StatusNotifierItem interface, as freedesktop and KDE define it. Cinnamon's tray, KDE's and GNOME's watch it.
constexpr const char * kInterface =
    "<node>"
    "  <interface name='org.kde.StatusNotifierItem'>"
    "    <method name='Activate'><arg name='x' type='i' direction='in'/><arg name='y' type='i' direction='in'/></method>"
    "    <method name='SecondaryActivate'><arg name='x' type='i' direction='in'/><arg name='y' type='i' direction='in'/></method>"
    "    <method name='ContextMenu'><arg name='x' type='i' direction='in'/><arg name='y' type='i' direction='in'/></method>"
    "    <method name='Scroll'><arg name='delta' type='i' direction='in'/><arg name='orientation' type='s' direction='in'/></method>"
    "    <property name='Category' type='s' access='read'/>"
    "    <property name='Id' type='s' access='read'/>"
    "    <property name='Title' type='s' access='read'/>"
    "    <property name='Status' type='s' access='read'/>"
    "    <property name='IconName' type='s' access='read'/>"
    "    <property name='IconPixmap' type='a(iiay)' access='read'/>"
    "    <property name='OverlayIconName' type='s' access='read'/>"
    "    <property name='ItemIsMenu' type='b' access='read'/>"
    "    <property name='Menu' type='o' access='read'/>"
    "    <property name='ToolTip' type='sa(iiay)ss' access='read'/>"
    "  </interface>"
    "</node>";

GVariant * empty_pixmaps() {
    GVariantBuilder builder;
    g_variant_builder_init(&builder, G_VARIANT_TYPE("a(iiay)"));
    return g_variant_builder_end(&builder);
}

// The icon as ARGB32, the format the tray takes: one (width, height, data) entry, a row of width pixels of
// alpha, red, green and blue bytes. A large icon is scaled to a side of 256, which every tray shows and which
// keeps the property small.
GVariant * icon_pixmap(GdkPixbuf * pixbuf) {
    if (pixbuf == nullptr) return empty_pixmaps();
    int width = gdk_pixbuf_get_width(pixbuf);
    int height = gdk_pixbuf_get_height(pixbuf);
    if (width <= 0 || height <= 0) return empty_pixmaps();
    GdkPixbuf * scaled = nullptr;
    const int limit = 256;
    if (width > limit || height > limit) {
        const double scale = std::min((double) limit / width, (double) limit / height);
        const int new_width = std::max(1, (int) (width * scale + 0.5));
        const int new_height = std::max(1, (int) (height * scale + 0.5));
        scaled = gdk_pixbuf_scale_simple(pixbuf, new_width, new_height, GDK_INTERP_BILINEAR);
        if (scaled != nullptr) {
            width = new_width;
            height = new_height;
        }
    }
    GdkPixbuf * source = scaled != nullptr ? scaled : pixbuf;
    GdkPixbuf * rgba = gdk_pixbuf_add_alpha(source, FALSE, 0, 0, 0);
    if (rgba == nullptr) {
        if (scaled != nullptr) g_object_unref(scaled);
        return empty_pixmaps();
    }
    const int channels = gdk_pixbuf_get_n_channels(rgba);
    const int rowstride = gdk_pixbuf_get_rowstride(rgba);
    const guchar * pixels = gdk_pixbuf_get_pixels(rgba);
    std::vector<unsigned char> data((size_t) width * height * 4);
    for (int y = 0; y < height; y++) {
        const guchar * row = pixels + (size_t) y * rowstride;
        for (int x = 0; x < width; x++) {
            const guchar * p = row + (size_t) x * channels;
            const size_t at = ((size_t) y * width + x) * 4;
            data[at + 0] = channels >= 4 ? p[3] : 255;
            data[at + 1] = p[0];
            data[at + 2] = p[1];
            data[at + 3] = p[2];
        }
    }
    g_object_unref(rgba);
    if (scaled != nullptr) g_object_unref(scaled);
    GVariantBuilder array;
    g_variant_builder_init(&array, G_VARIANT_TYPE("a(iiay)"));
    GVariantBuilder item;
    g_variant_builder_init(&item, G_VARIANT_TYPE("(iiay)"));
    g_variant_builder_add(&item, "i", width);
    g_variant_builder_add(&item, "i", height);
    g_variant_builder_add_value(&item, g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, data.data(), data.size(), 1));
    g_variant_builder_add_value(&array, g_variant_builder_end(&item));
    return g_variant_builder_end(&array);
}

GVariant * tool_tip(const std::string & title) {
    GVariantBuilder pixmaps;
    g_variant_builder_init(&pixmaps, G_VARIANT_TYPE("a(iiay)"));
    GVariantBuilder builder;
    g_variant_builder_init(&builder, G_VARIANT_TYPE("(sa(iiay)ss)"));
    g_variant_builder_add(&builder, "s", "");
    g_variant_builder_add_value(&builder, g_variant_builder_end(&pixmaps));
    g_variant_builder_add(&builder, "s", title.c_str());
    g_variant_builder_add(&builder, "s", "");
    return g_variant_builder_end(&builder);
}

void emit_signal(GDBusConnection * connection, const char * name) {
    if (connection == nullptr) return;
    g_dbus_connection_emit_signal(connection, nullptr, "/StatusNotifierItem", "org.kde.StatusNotifierItem", name, nullptr,
                                  nullptr);
}

void set_title(TrayState * self, const std::string & title) {
    if (title == self->title) return;
    self->title = title;
    if (self->connection == nullptr) return;
    GVariantBuilder changed;
    g_variant_builder_init(&changed, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&changed, "{sv}", "Title", g_variant_new_string(title.c_str()));
    g_variant_builder_add(&changed, "{sv}", "ToolTip", tool_tip(title));
    GVariantBuilder parameters;
    g_variant_builder_init(&parameters, G_VARIANT_TYPE("(sa{sv}as)"));
    g_variant_builder_add(&parameters, "s", "org.kde.StatusNotifierItem");
    g_variant_builder_add_value(&parameters, g_variant_builder_end(&changed));
    g_variant_builder_add_value(&parameters, g_variant_new_strv(nullptr, 0));
    GVariant * message = g_variant_builder_end(&parameters);
    // The signal takes the message's reference with it.
    g_dbus_connection_emit_signal(self->connection, nullptr, "/StatusNotifierItem", "org.freedesktop.DBus.Properties",
                                  "PropertiesChanged", message, nullptr);
    emit_signal(self->connection, "NewTitle");
    emit_signal(self->connection, "NewToolTip");
}

void show_menu(TrayState * self, int x, int y) {
    Display * display = XOpenDisplay(nullptr);
    if (display == nullptr) return;
    XSetErrorHandler([](Display *, XErrorEvent *) { return 0; });
    const int screen = DefaultScreen(display);
    const Window root = RootWindow(display, screen);
    XFontStruct * font = XLoadQueryFont(display, "fixed");
    const int width = 120, height = 36;
    XSetWindowAttributes attributes = {};
    attributes.override_redirect = True;
    attributes.background_pixel = WhitePixel(display, screen);
    attributes.border_pixel = BlackPixel(display, screen);
    attributes.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask | KeyPressMask;
    const Window menu = XCreateWindow(display, root, x, y, (unsigned) width, (unsigned) height, 1, CopyFromParent,
                                      InputOutput, CopyFromParent,
                                      CWOverrideRedirect | CWBackPixel | CWBorderPixel | CWEventMask, &attributes);
    XMapRaised(display, menu);
    XSetInputFocus(display, menu, RevertToPointerRoot, CurrentTime);
    XGrabPointer(display, menu, False, ButtonPressMask | ButtonReleaseMask, GrabModeAsync, GrabModeAsync, None, None,
                 CurrentTime);
    XFlush(display);
    bool quit = false;
    while (true) {
        XEvent event;
        XNextEvent(display, &event);
        if (event.type == Expose) {
            XDrawRectangle(display, menu, DefaultGC(display, screen), 0, 0, (unsigned) width - 1, (unsigned) height - 1);
            if (font != nullptr) XDrawString(display, menu, DefaultGC(display, screen), 8, height / 2 + 4, "Quit", 4);
        } else if (event.type == ButtonRelease) {
            quit = event.xbutton.x >= 0 && event.xbutton.x < width && event.xbutton.y >= 0 && event.xbutton.y < height;
            break;
        } else if (event.type == KeyPress) {
            if (XLookupKeysym(&event.xkey, 0) == XK_Escape) break;
        }
    }
    XUngrabPointer(display, CurrentTime);
    XDestroyWindow(display, menu);
    XSync(display, False);
    if (font != nullptr) XFreeFont(display, font);
    XCloseDisplay(display);
    if (quit) g_main_loop_quit(self->loop);
}

gboolean on_timer(gpointer data) {
    TrayState * self = static_cast<TrayState *>(data);
    self->timer = 0;
    std::function<void()> on_expire = self->on_expire;
    self->on_expire = nullptr;
    if (on_expire) on_expire();
    return G_SOURCE_REMOVE;
}

gboolean on_signal(gpointer data) {
    TrayState * self = static_cast<TrayState *>(data);
    g_main_loop_quit(self->loop);
    return G_SOURCE_REMOVE;
}

void method_call(GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar * method_name,
                 GVariant * parameters, GDBusMethodInvocation * invocation, gpointer user_data) {
    TrayState * self = static_cast<TrayState *>(user_data);
    if (g_strcmp0(method_name, "ContextMenu") == 0) {
        gint32 x = 0, y = 0;
        g_variant_get(parameters, "(ii)", &x, &y);
        show_menu(self, x, y);
        g_dbus_method_invocation_return_value(invocation, nullptr);
    } else if (g_strcmp0(method_name, "Activate") == 0 || g_strcmp0(method_name, "SecondaryActivate") == 0 ||
               g_strcmp0(method_name, "Scroll") == 0) {
        g_dbus_method_invocation_return_value(invocation, nullptr);
    } else {
        g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD, "no method %s",
                                              method_name);
    }
}

GVariant * get_property(GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar * property_name,
                        GError ** error, gpointer user_data) {
    TrayState * self = static_cast<TrayState *>(user_data);
    if (g_strcmp0(property_name, "Category") == 0) return g_variant_new_string("ApplicationStatus");
    if (g_strcmp0(property_name, "Id") == 0) return g_variant_new_string("talka");
    if (g_strcmp0(property_name, "Title") == 0) return g_variant_new_string(self->title.c_str());
    if (g_strcmp0(property_name, "Status") == 0) return g_variant_new_string("Active");
    if (g_strcmp0(property_name, "IconName") == 0) return g_variant_new_string("talka");
    if (g_strcmp0(property_name, "IconPixmap") == 0) return icon_pixmap(self->icon);
    if (g_strcmp0(property_name, "OverlayIconName") == 0) return g_variant_new_string("");
    if (g_strcmp0(property_name, "ItemIsMenu") == 0) return g_variant_new_boolean(FALSE);
    if (g_strcmp0(property_name, "Menu") == 0) return g_variant_new_object_path("/NO_DBUSMENU");
    if (g_strcmp0(property_name, "ToolTip") == 0) return tool_tip(self->title);
    g_set_error(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_PROPERTY, "no property %s", property_name);
    return nullptr;
}

gboolean set_property(GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar *, GVariant *,
                      GError ** error, gpointer) {
    g_set_error(error, G_DBUS_ERROR, G_DBUS_ERROR_ACCESS_DENIED, "the item's properties are read only");
    return FALSE;
}

const GDBusInterfaceVTable kVtable = {method_call, get_property, set_property};

struct TitleUpdate {
    TrayState * state;
    std::string title;
};

// Runs a job on the main loop's thread and waits for it: the key's thread and the worker thread change the tooltip
// and the timer, and the main loop owns them.
void invoke_blocking(GMainContext * context, const std::function<void()> & job) {
    if (g_main_context_is_owner(context)) {
        job();
        return;
    }
    struct Block {
        std::mutex mutex;
        std::condition_variable done;
        bool ready = false;
        const std::function<void()> * job;
    };
    Block block;
    block.job = &job;
    g_main_context_invoke(context, [](gpointer data) -> gboolean {
        Block * block = static_cast<Block *>(data);
        (*block->job)();
        {
            std::lock_guard<std::mutex> lock(block->mutex);
            block->ready = true;
        }
        block->done.notify_all();
        return G_SOURCE_REMOVE;
    }, &block);
    std::unique_lock<std::mutex> lock(block.mutex);
    block.done.wait(lock, [&block] { return block.ready; });
}

}  // namespace

Tray::Tray(const std::string & tooltip, const std::string & icon_path) : state_(new TrayState) {
    state_->title = tooltip;
    if (icon_path.empty() == false) {
        GError * icon_error = nullptr;
        state_->icon = gdk_pixbuf_new_from_file(icon_path.c_str(), &icon_error);
        if (state_->icon == nullptr) {
            log("TalkA: cannot read the icon at %s (%s); the tray shows a generic one\n", icon_path.c_str(),
                icon_error != nullptr ? icon_error->message : "none");
            if (icon_error != nullptr) g_error_free(icon_error);
        }
    }
    state_->context = g_main_context_default();
    state_->loop = g_main_loop_new(state_->context, FALSE);
    GError * error = nullptr;
    state_->connection = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &error);
    if (state_->connection == nullptr) {
        log("TalkA: no session bus (%s); the tray icon is not shown\n", error != nullptr ? error->message : "none");
        if (error != nullptr) g_error_free(error);
        return;
    }
    state_->info = g_dbus_node_info_new_for_xml(kInterface, &error);
    if (state_->info == nullptr) {
        log("TalkA: cannot read the tray's interface (%s); the tray icon is not shown\n",
            error != nullptr ? error->message : "none");
        if (error != nullptr) g_error_free(error);
        return;
    }
    state_->registration = g_dbus_connection_register_object(state_->connection, "/StatusNotifierItem",
                                                             state_->info->interfaces[0], &kVtable, state_.get(),
                                                             nullptr, &error);
    if (state_->registration == 0) {
        log("TalkA: cannot register the tray's object (%s); the tray icon is not shown\n",
            error != nullptr ? error->message : "none");
        if (error != nullptr) g_error_free(error);
        return;
    }
    // The watcher, which the desktop's tray owns, is told of this item; without it there is no icon.
    GVariant * reply = g_dbus_connection_call_sync(state_->connection, "org.kde.StatusNotifierWatcher",
                                                   "/StatusNotifierWatcher", "org.kde.StatusNotifierWatcher",
                                                   "RegisterStatusNotifierItem",
                                                   g_variant_new("(s)", g_dbus_connection_get_unique_name(state_->connection)),
                                                   nullptr, G_DBUS_CALL_FLAGS_NONE, -1, nullptr, &error);
    if (reply != nullptr) {
        g_variant_unref(reply);
    } else {
        log("TalkA: the tray's watcher did not take the item (%s)\n", error != nullptr ? error->message : "none");
        if (error != nullptr) g_error_free(error);
    }
}

Tray::~Tray() {
    invoke_blocking(state_->context, [this] {
        if (state_->timer != 0) g_source_remove(state_->timer);
        state_->timer = 0;
        state_->on_expire = nullptr;
    });
    if (state_->registration != 0) g_dbus_connection_unregister_object(state_->connection, state_->registration);
    if (state_->info != nullptr) g_dbus_node_info_unref(state_->info);
    if (state_->loop != nullptr) g_main_loop_unref(state_->loop);
    if (state_->connection != nullptr) g_object_unref(state_->connection);
    if (state_->icon != nullptr) g_object_unref(state_->icon);
}

void Tray::set_text(const std::string & text) {
    if (g_main_context_is_owner(state_->context)) {
        set_title(state_.get(), text);
        return;
    }
    TitleUpdate * update = new TitleUpdate{state_.get(), text};
    g_main_context_invoke(state_->context, [](gpointer data) -> gboolean {
        TitleUpdate * update = static_cast<TitleUpdate *>(data);
        set_title(update->state, update->title);
        delete update;
        return G_SOURCE_REMOVE;
    }, update);
}

void Tray::start_timer(unsigned milliseconds, std::function<void()> on_expire) {
    invoke_blocking(state_->context, [this, milliseconds, job = std::move(on_expire)]() mutable {
        if (state_->timer != 0) g_source_remove(state_->timer);
        state_->timer = 0;
        state_->on_expire = std::move(job);
        if (state_->on_expire) state_->timer = g_timeout_add(milliseconds, on_timer, state_.get());
    });
}

void Tray::stop_timer() {
    invoke_blocking(state_->context, [this] {
        if (state_->timer != 0) g_source_remove(state_->timer);
        state_->timer = 0;
        state_->on_expire = nullptr;
    });
}

void Tray::run() {
    g_unix_signal_add(SIGINT, on_signal, state_.get());
    g_unix_signal_add(SIGTERM, on_signal, state_.get());
    if (state_->connection == nullptr) log("TalkA: the tray icon is not shown; quit with SIGINT\n");
    g_main_loop_run(state_->loop);
}
