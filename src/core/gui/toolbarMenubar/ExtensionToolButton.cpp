#include "ExtensionToolButton.h"

#include <utility>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>

#include "extensions/ExtensionManifest.h"
#include "filesystem.h"
#include "util/gtk4_helper.h"

namespace {

struct ExtensionToolClickCtx {
    srb::ext::SersifExtensionService* svc = nullptr;
    std::string canonicalCommandId;
};

void onExtensionToolTriggered(gpointer userData) {
    auto* ctx = static_cast<ExtensionToolClickCtx*>(userData);
    if (ctx && ctx->svc && !ctx->canonicalCommandId.empty()) {
        (void)ctx->svc->executeCanonicalCommand(ctx->canonicalCommandId);
    }
}

void destroyClickCtx(gpointer userData, GClosure*) { delete static_cast<ExtensionToolClickCtx*>(userData); }

}  // namespace

ExtensionToolButton::ExtensionToolButton(srb::ext::RegisteredToolbarTool tool, srb::ext::SersifExtensionService* svc,
                                         std::string locale):
        AbstractToolItem(tool.canonicalToolId, Category::PLUGINS),
        tool(std::move(tool)),
        svc(svc),
        locale(std::move(locale)) {}

ExtensionToolButton::~ExtensionToolButton() = default;

std::string ExtensionToolButton::getToolDisplayName() const { return tool.spec.label.resolve(locale); }

GtkWidget* ExtensionToolButton::getNewToolIcon() const {
    if (!tool.spec.icon.empty()) {
        if (auto icoPath = srb::ext::resolveSafeExtensionAssetPath(tool.installDir, tool.spec.icon);
            icoPath && fs::exists(*icoPath)) {
            GError* err = nullptr;
            const auto u8 = icoPath->u8string();
            const std::string pStr(reinterpret_cast<const char*>(u8.data()), u8.size());
            if (GdkPixbuf* pb = gdk_pixbuf_new_from_file_at_scale(pStr.c_str(), 20, 20, TRUE, &err)) {
                GtkWidget* img = gtk_image_new_from_pixbuf(pb);
                g_object_unref(pb);
                if (err) {
                    g_error_free(err);
                }
                return img;
            }
            if (err) {
                g_error_free(err);
            }
        }
    }
    return gtk_image_new_from_icon_name("sersif-act-extensions", GTK_ICON_SIZE_SMALL_TOOLBAR);
}

srb::util::WidgetSPtr ExtensionToolButton::createItem(bool) {
    GtkWidget* btn = gtk_button_new();
    gtk_widget_set_can_focus(btn, false);
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    gtk_widget_add_css_class(btn, "sersif-ext-tool-btn");
    gtk_button_set_child(GTK_BUTTON(btn), getNewToolIcon());

    const std::string label = getToolDisplayName();
    const std::string desc = tool.spec.description.resolve(locale);
    const std::string& tip = !desc.empty() ? desc : label;
    if (!tip.empty()) {
        gtk_widget_set_tooltip_text(btn, tip.c_str());
    }

    g_signal_connect_data(btn, "clicked",
                          G_CALLBACK(+[](GtkButton*, gpointer d) { onExtensionToolTriggered(d); }),
                          new ExtensionToolClickCtx{this->svc, this->tool.canonicalCommandId}, destroyClickCtx,
                          GConnectFlags(0));

    GtkToolItem* it = gtk_tool_item_new();
    gtk_container_add(GTK_CONTAINER(it), btn);

    auto createProxy = [this, &label]() {
        GtkWidget* proxy = gtk_menu_item_new();
        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_container_add(GTK_CONTAINER(proxy), box);
        gtk_box_append(GTK_BOX(box), getNewToolIcon());
        gtk_box_append(GTK_BOX(box), gtk_label_new(label.c_str()));

        g_signal_connect_data(proxy, "activate",
                              G_CALLBACK(+[](GtkMenuItem*, gpointer d) { onExtensionToolTriggered(d); }),
                              new ExtensionToolClickCtx{this->svc, this->tool.canonicalCommandId}, destroyClickCtx,
                              GConnectFlags(0));

        return proxy;
    };
    gtk_tool_item_set_proxy_menu_item(it, tool.canonicalToolId.c_str(), createProxy());

    return srb::util::WidgetSPtr(GTK_WIDGET(it), srb::util::adopt);
}
