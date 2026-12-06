#include "ColorToolItem.h"

#include <cstdio>   // for snprintf
#include <utility>  // for move

#include "enums/Action.enum.h"                  // for Action
#include "gui/toolbarMenubar/icon/ColorIcon.h"  // for ColorIcon
#include "util/GtkUtil.h"                       // for setToggleButtonUnreleasable
#include "util/gtk4_helper.h"                   // for gtk_button_set_child

namespace {
void applySwatchRingCss(GtkWidget* btn, Color c, GtkCssProvider*& existingProvider) {
    const double lum = (0.299 * c.red + 0.587 * c.green + 0.114 * c.blue) / 255.0;
    char hexBuf[16];
    if (lum > 0.78) {
        std::snprintf(hexBuf, sizeof(hexBuf), "#64748b");
    } else if (lum < 0.14) {
        std::snprintf(hexBuf, sizeof(hexBuf), "#e2e8f0");
    } else {
        std::snprintf(hexBuf, sizeof(hexBuf), "#%02x%02x%02x", c.red, c.green, c.blue);
    }
    char cssBuf[192];
    std::snprintf(cssBuf, sizeof(cssBuf),
                  "button.sersif-color-btn:checked { border-color: %s; background-color: rgba(255, 255, 255, 0.16); }",
                  hexBuf);
    if (!existingProvider) {
        existingProvider = gtk_css_provider_new();
        gtk_style_context_add_provider(gtk_widget_get_style_context(btn), GTK_STYLE_PROVIDER(existingProvider),
                                       GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 20);
    }
    gtk_css_provider_load_from_data(existingProvider, cssBuf, -1, nullptr);
}
}  // namespace

ColorToolItem::ColorToolItem(NamedColor namedColor, const std::optional<Recolor>& recolor):
        AbstractToolItem(std::string("COLOR(") + std::to_string(namedColor.getIndex()) + ")", Category::COLORS),
        namedColor(std::move(namedColor)),
        target(xoj::util::makeGVariantSPtr(this->namedColor.getColor())) {
    if (recolor) {
        secondaryColor = std::make_optional(recolor->convertColor(namedColor.getColor()));
    } else {
        secondaryColor = std::nullopt;
    }
}

ColorToolItem::~ColorToolItem() {
    if (this->ringCssProvider) {
        g_object_unref(this->ringCssProvider);
        this->ringCssProvider = nullptr;
    }
}

auto ColorToolItem::getColor() const -> Color { return this->namedColor.getColor(); }

auto ColorToolItem::createItem(bool) -> xoj::util::WidgetSPtr {
    auto* btn = gtk_toggle_button_new();
    gtk_widget_set_can_focus(btn, false);  // todo(gtk4) not necessary anymore
    gtk_widget_add_css_class(btn, "sersif-color-btn");
    this->colorButton = btn;
    if (this->ringCssProvider) {
        g_object_unref(this->ringCssProvider);
        this->ringCssProvider = nullptr;
    }
    applySwatchRingCss(btn, this->namedColor.getColor(), this->ringCssProvider);
    g_signal_connect(btn, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer selfPtr) {
                         auto* self = static_cast<ColorToolItem*>(selfPtr);
                         self->colorButton = nullptr;
                         if (self->ringCssProvider) {
                             g_object_unref(self->ringCssProvider);
                             self->ringCssProvider = nullptr;
                         }
                     }),
                     this);
    auto actionName = std::string("win.") + Action_toString(Action::TOOL_COLOR);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(btn), actionName.data());
    gtk_actionable_set_action_target_value(GTK_ACTIONABLE(btn), target.get());
    xoj::util::gtk::setToggleButtonUnreleasable(GTK_TOGGLE_BUTTON(btn));

    gtk_widget_set_tooltip_text(btn, this->namedColor.getName().c_str());
    gtk_button_set_child(GTK_BUTTON(btn), getNewToolIcon());


    // For the sake of deprecated GtkToolbar, wrap the button in a GtkToolItem
    // Todo(gtk4): remove
    GtkToolItem* it = gtk_tool_item_new();
    gtk_widget_add_css_class(GTK_WIDGET(it), "sersif-color-toolitem");
    gtk_container_add(GTK_CONTAINER(it), btn);
    /// Makes a proxy item for the toolbar's overflow menu
    auto createProxy = [this]() {
        GtkWidget* proxy = gtk_check_menu_item_new();
        gtk_check_menu_item_set_draw_as_radio(GTK_CHECK_MENU_ITEM(proxy), true);

        auto* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_container_add(GTK_CONTAINER(proxy), box);
        gtk_box_append(GTK_BOX(box), getNewToolIcon());
        gtk_box_append(GTK_BOX(box), gtk_label_new(getToolDisplayName().c_str()));

        gtk_actionable_set_action_name(GTK_ACTIONABLE(proxy),
                                       (std::string("win.") + Action_toString(Action::TOOL_COLOR)).c_str());
        if (target) {
            gtk_actionable_set_action_target_value(GTK_ACTIONABLE(proxy), target.get());
        }
        xoj::util::gtk::fixActionableInitialSensitivity(GTK_ACTIONABLE(proxy));
        return proxy;
    };
    gtk_tool_item_set_proxy_menu_item(it, "", createProxy());
    return xoj::util::WidgetSPtr(GTK_WIDGET(it), xoj::util::adopt);
}

auto ColorToolItem::getToolDisplayName() const -> std::string { return this->namedColor.getName(); }

auto ColorToolItem::getNewToolIcon() const -> GtkWidget* {
    return ColorIcon::newGtkImage(this->namedColor.getColor(), 18, true, this->secondaryColor);
}

void ColorToolItem::updateColor(const Palette& palette) {
    this->namedColor = palette.getColorAt(this->namedColor.getIndex());
    this->target = xoj::util::makeGVariantSPtr(this->namedColor.getColor());
    if (this->colorButton && GTK_IS_WIDGET(this->colorButton)) {
        gtk_actionable_set_action_target_value(GTK_ACTIONABLE(this->colorButton), this->target.get());
        gtk_widget_set_tooltip_text(this->colorButton, this->namedColor.getName().c_str());
        gtk_button_set_child(GTK_BUTTON(this->colorButton), getNewToolIcon());
        applySwatchRingCss(this->colorButton, this->namedColor.getColor(), this->ringCssProvider);
    }
}

void ColorToolItem::updateSecondaryColor(const std::optional<Recolor>& recolor) {
    if (recolor) {
        secondaryColor = std::make_optional(recolor->convertColor(namedColor.getColor()));
    } else {
        secondaryColor = std::nullopt;
    }
    if (this->colorButton && GTK_IS_WIDGET(this->colorButton)) {
        gtk_button_set_child(GTK_BUTTON(this->colorButton), getNewToolIcon());
    }
}
