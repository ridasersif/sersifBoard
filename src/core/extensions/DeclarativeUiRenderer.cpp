#include "DeclarativeUiRenderer.h"

#include <algorithm>
#include <memory>

#include <glib.h>

#include "ExtensionManifest.h"
#include "util/gtk4_helper.h"

namespace srb::ext {

namespace {

struct CallbackHolder {
    DeclarativeEventCallback cb;
    std::string componentId;
    std::string actionName;
};

void destroyCallbackHolder(gpointer data, GClosure*) { delete static_cast<CallbackHolder*>(data); }

GtkWidget* renderNode(const srb::json::JsonValue& node,
                      const std::map<std::string, srb::json::JsonValue, std::less<>>& stateCtx,
                      const DeclarativeEventCallback& onEvent, int depth) {
    if (!node.isObject() || depth > 16) {
        return nullptr;
    }

    // Evaluate safe visibleWhen / enabledWhen
    const std::string visExpr = node.getString("visibleWhen");
    if (!visExpr.empty() && !evaluateWhenExpression(visExpr, stateCtx)) {
        return nullptr;
    }
    const std::string enExpr = node.getString("enabledWhen");
    const bool sensitive = enExpr.empty() || evaluateWhenExpression(enExpr, stateCtx);

    const std::string type = node.getString("type");
    const std::string id = node.getString("id");
    const std::string text = node.getString("text");
    const std::string variant = node.getString("variant", "default");
    const int spacing = static_cast<int>(std::clamp<int64_t>(node.getInt("spacing", 8), 0, 32));
    const std::string onAction = node.getString("onAction", id);

    GtkWidget* widget = nullptr;

    if (type == "vbox" || type == "hbox" || type == "card") {
        const GtkOrientation orient = (type == "hbox") ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL;
        widget = gtk_box_new(orient, spacing);
        if (type == "card") {
            gtk_widget_add_css_class(widget, "sersif-modal-card");
        }
        if (const auto* children = node.find("children"); children && children->isArray()) {
            for (const auto& ch: children->asArray()) {
                if (GtkWidget* cw = renderNode(ch, stateCtx, onEvent, depth + 1)) {
                    gtk_box_append(GTK_BOX(widget), cw);
                }
            }
        }
    } else if (type == "grid") {
        widget = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(widget), static_cast<guint>(spacing));
        gtk_grid_set_column_spacing(GTK_GRID(widget), static_cast<guint>(spacing));
        const int cols = static_cast<int>(std::clamp<int64_t>(node.getInt("columns", 2), 1, 6));
        int idx = 0;
        if (const auto* children = node.find("children"); children && children->isArray()) {
            for (const auto& ch: children->asArray()) {
                if (GtkWidget* cw = renderNode(ch, stateCtx, onEvent, depth + 1)) {
                    gtk_grid_attach(GTK_GRID(widget), cw, idx % cols, idx / cols, 1, 1);
                    ++idx;
                }
            }
        }
    } else if (type == "scroll") {
        widget = gtk_scrolled_window_new(nullptr, nullptr);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(widget), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
        if (const auto* children = node.find("children"); children && children->isArray() && !children->asArray().empty()) {
            if (GtkWidget* cw = renderNode(children->asArray().front(), stateCtx, onEvent, depth + 1)) {
                gtk_container_add(GTK_CONTAINER(widget), cw);
            }
        }
    } else if (type == "label" || type == "badge") {
        widget = gtk_label_new(text.c_str());
        gtk_label_set_xalign(GTK_LABEL(widget), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(widget), TRUE);
        if (type == "badge") {
            gtk_widget_add_css_class(widget, "sersif-ext-badge");
        } else if (variant == "muted") {
            gtk_widget_add_css_class(widget, "dim-label");
        }
    } else if (type == "markdown") {
        widget = gtk_label_new(nullptr);
        gtk_label_set_xalign(GTK_LABEL(widget), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(widget), TRUE);
        const std::string safeMarkup = DeclarativeUiRenderer::markdownToSafePangoMarkup(text);
        gtk_label_set_markup(GTK_LABEL(widget), safeMarkup.c_str());
    } else if (type == "separator") {
        widget = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    } else if (type == "progress") {
        widget = gtk_progress_bar_new();
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(widget), std::clamp(node.getDouble("value", 0.0), 0.0, 1.0));
        if (!text.empty()) {
            gtk_progress_bar_set_text(GTK_PROGRESS_BAR(widget), text.c_str());
            gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(widget), TRUE);
        }
    } else if (type == "button") {
        widget = gtk_button_new_with_label(text.c_str());
        if (variant == "primary") {
            gtk_widget_add_css_class(widget, "suggested-action");
        } else if (variant == "danger") {
            gtk_widget_add_css_class(widget, "destructive-action");
        }
        if (onEvent) {
            auto* holder = new CallbackHolder{onEvent, id, onAction};
            g_signal_connect_data(
                    widget, "clicked",
                    G_CALLBACK(+[](GtkButton*, gpointer data) {
                        auto* h = static_cast<CallbackHolder*>(data);
                        if (h && h->cb) {
                            h->cb(h->componentId, "click", srb::json::JsonValue(h->actionName));
                        }
                    }),
                    holder, destroyCallbackHolder, GConnectFlags(0));
        }
    } else if (type == "switch") {
        widget = gtk_switch_new();
        gtk_switch_set_active(GTK_SWITCH(widget), node.getBool("value", false) ? TRUE : FALSE);
        if (onEvent) {
            auto* holder = new CallbackHolder{onEvent, id, onAction};
            g_signal_connect_data(
                    widget, "notify::active",
                    G_CALLBACK(+[](GObject* obj, GParamSpec*, gpointer data) {
                        auto* h = static_cast<CallbackHolder*>(data);
                        if (h && h->cb) {
                            const bool active = gtk_switch_get_active(GTK_SWITCH(obj)) == TRUE;
                            h->cb(h->componentId, "change", srb::json::JsonValue(active));
                        }
                    }),
                    holder, destroyCallbackHolder, GConnectFlags(0));
        }
    } else if (type == "toggle") {
        widget = gtk_check_button_new_with_label(text.c_str());
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(widget), node.getBool("value", false) ? TRUE : FALSE);
        if (onEvent) {
            auto* holder = new CallbackHolder{onEvent, id, onAction};
            g_signal_connect_data(
                    widget, "toggled",
                    G_CALLBACK(+[](GtkToggleButton* btn, gpointer data) {
                        auto* h = static_cast<CallbackHolder*>(data);
                        if (h && h->cb) {
                            const bool active = gtk_toggle_button_get_active(btn) == TRUE;
                            h->cb(h->componentId, "change", srb::json::JsonValue(active));
                        }
                    }),
                    holder, destroyCallbackHolder, GConnectFlags(0));
        }
    } else if (type == "slider") {
        const double mn = node.getDouble("min", 0.0);
        const double mx = node.getDouble("max", 100.0);
        const double step = std::max(0.01, node.getDouble("step", 1.0));
        widget = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, mn, mx, step);
        gtk_range_set_value(GTK_RANGE(widget), node.getDouble("value", mn));
        if (onEvent) {
            auto* holder = new CallbackHolder{onEvent, id, onAction};
            g_signal_connect_data(
                    widget, "value-changed",
                    G_CALLBACK(+[](GtkRange* r, gpointer data) {
                        auto* h = static_cast<CallbackHolder*>(data);
                        if (h && h->cb) {
                            h->cb(h->componentId, "change", srb::json::JsonValue(gtk_range_get_value(r)));
                        }
                    }),
                    holder, destroyCallbackHolder, GConnectFlags(0));
        }
    } else if (type == "spin") {
        const double mn = node.getDouble("min", 0.0);
        const double mx = node.getDouble("max", 100.0);
        const double step = std::max(0.01, node.getDouble("step", 1.0));
        widget = gtk_spin_button_new_with_range(mn, mx, step);
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(widget), node.getDouble("value", mn));
        if (onEvent) {
            auto* holder = new CallbackHolder{onEvent, id, onAction};
            g_signal_connect_data(
                    widget, "value-changed",
                    G_CALLBACK(+[](GtkSpinButton* s, gpointer data) {
                        auto* h = static_cast<CallbackHolder*>(data);
                        if (h && h->cb) {
                            h->cb(h->componentId, "change", srb::json::JsonValue(gtk_spin_button_get_value(s)));
                        }
                    }),
                    holder, destroyCallbackHolder, GConnectFlags(0));
        }
    } else if (type == "text") {
        widget = gtk_entry_new();
        gtk_entry_set_text(GTK_ENTRY(widget), node.getString("value").c_str());
        if (!text.empty()) {
            gtk_entry_set_placeholder_text(GTK_ENTRY(widget), text.c_str());
        }
        if (onEvent) {
            auto* holder = new CallbackHolder{onEvent, id, onAction};
            g_signal_connect_data(
                    widget, "activate",
                    G_CALLBACK(+[](GtkEntry* e, gpointer data) {
                        auto* h = static_cast<CallbackHolder*>(data);
                        if (h && h->cb) {
                            h->cb(h->componentId, "submit", srb::json::JsonValue(std::string(gtk_entry_get_text(e))));
                        }
                    }),
                    holder, destroyCallbackHolder, GConnectFlags(0));
        }
    } else if (type == "select") {
        widget = gtk_combo_box_text_new();
        const std::string curVal = node.getString("value");
        if (const auto* opts = node.find("options"); opts && opts->isArray()) {
            for (const auto& o: opts->asArray()) {
                if (o.isObject()) {
                    const std::string val = o.getString("value");
                    const std::string lbl = o.getString("label", val);
                    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(widget), val.c_str(), lbl.c_str());
                }
            }
        }
        if (!curVal.empty()) {
            gtk_combo_box_set_active_id(GTK_COMBO_BOX(widget), curVal.c_str());
        } else {
            gtk_combo_box_set_active(GTK_COMBO_BOX(widget), 0);
        }
        if (onEvent) {
            auto* holder = new CallbackHolder{onEvent, id, onAction};
            g_signal_connect_data(
                    widget, "changed",
                    G_CALLBACK(+[](GtkComboBox* cb, gpointer data) {
                        auto* h = static_cast<CallbackHolder*>(data);
                        if (h && h->cb) {
                            const char* activeId = gtk_combo_box_get_active_id(cb);
                            h->cb(h->componentId, "change", srb::json::JsonValue(activeId ? activeId : ""));
                        }
                    }),
                    holder, destroyCallbackHolder, GConnectFlags(0));
        }
    }

    if (widget) {
        gtk_widget_set_sensitive(widget, sensitive ? TRUE : FALSE);
    }
    return widget;
}

}  // namespace

std::string DeclarativeUiRenderer::markdownToSafePangoMarkup(std::string_view markdown) {
    // Strictly escape ALL XML entities first via g_markup_escape_text() to prevent markup injection
    gchar* escaped = g_markup_escape_text(markdown.data(), static_cast<gssize>(markdown.size()));
    if (!escaped) {
        return {};
    }
    std::string text(escaped);
    g_free(escaped);

    // Lightweight safe inline **bold** conversion on already-escaped text
    std::string out;
    out.reserve(text.size() + 32);
    size_t pos = 0;
    while (pos < text.size()) {
        if (pos + 1 < text.size() && text[pos] == '*' && text[pos + 1] == '*') {
            const size_t close = text.find("**", pos + 2);
            if (close != std::string::npos && close > pos + 2) {
                out += "<b>";
                out.append(text, pos + 2, close - (pos + 2));
                out += "</b>";
                pos = close + 2;
                continue;
            }
        }
        out.push_back(text[pos++]);
    }
    return out;
}

GtkWidget* DeclarativeUiRenderer::buildWidgetTree(const srb::json::JsonValue& docOrNode,
                                                  DeclarativeEventCallback onEvent) {
    if (!docOrNode.isObject()) {
        return nullptr;
    }
    std::map<std::string, srb::json::JsonValue, std::less<>> stateCtx;
    if (const auto* st = docOrNode.find("state"); st && st->isObject()) {
        for (const auto& [k, v]: st->asObject()) {
            stateCtx["$state." + k] = v;
            stateCtx[k] = v;
        }
    }
    const srb::json::JsonValue* root = docOrNode.find("root");
    if (!root) {
        root = &docOrNode;
    }
    return renderNode(*root, stateCtx, onEvent, 0);
}

}  // namespace srb::ext
