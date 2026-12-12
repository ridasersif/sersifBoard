#include "DrawingTypeComboToolButton.h"

#include <algorithm>  // for find_if
#include <atomic>
#include <memory>
#include <utility>    // for move

#include <gtk/gtk.h>

#include "control/Control.h"
#include "control/actions/ActionDatabase.h"
#include "control/settings/Settings.h"
#include "extensions/SersifExtensionService.h"
#include "gui/IconNameHelper.h"
#include "util/glib_casts.h"
#include "util/gtk4_helper.h"  // for gtk_popover_new
#include "util/i18n.h"

/// Returns a floating ref
static GtkWidget* createPopoverEntry(const DrawingTypeComboToolButton::Entry& e) {
    GtkWidget* entry = gtk_toggle_button_new();
    gtk_widget_set_can_focus(entry, false);  // todo(gtk4) not necessary anymore
    auto actionName = std::string("win.") + g_action_get_name(G_ACTION(e.gAction.get()));
    gtk_actionable_set_action_name(GTK_ACTIONABLE(entry), actionName.data());
    GtkBox* box = GTK_BOX(gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6));
    gtk_button_set_child(GTK_BUTTON(entry), GTK_WIDGET(box));
    gtk_box_append(box, gtk_image_new_from_icon_name(e.icon.c_str(), GTK_ICON_SIZE_SMALL_TOOLBAR));
    gtk_box_append(box, gtk_label_new(e.name.c_str()));
    gtk_widget_set_tooltip_text(entry, e.name.c_str());
    return entry;
}

static auto makeEntries(IconNameHelper& icons, const ActionDatabase& db)
        -> std::shared_ptr<EnumIndexedArray<DrawingTypeComboToolButton::Entry, DrawingTypeComboToolButton::Type>> {
    using Type = DrawingTypeComboToolButton::Type;
    using Entry = DrawingTypeComboToolButton::Entry;
    auto res = std::make_shared<EnumIndexedArray<Entry, Type>>();
    auto& entries = *res;
    entries[Type::RECTANGLE] = Entry(_("Draw Rectangle"), icons.iconName("draw-rect"), db, Action::TOOL_DRAW_RECTANGLE);
    entries[Type::ELLIPSE] = Entry(_("Draw Ellipse"), icons.iconName("draw-ellipse"), db, Action::TOOL_DRAW_ELLIPSE);
    entries[Type::ARROW] = Entry(_("Draw Arrow"), icons.iconName("draw-arrow"), db, Action::TOOL_DRAW_ARROW);
    entries[Type::DOUBLE_ARROW] =
            Entry(_("Draw Double Arrow"), icons.iconName("draw-double-arrow"), db, Action::TOOL_DRAW_DOUBLE_ARROW);
    entries[Type::LINE] = Entry(_("Draw Line"), icons.iconName("draw-line"), db, Action::TOOL_DRAW_LINE);
    entries[Type::COORDINATE_SYSTEM] = Entry(_("Draw coordinate system"), icons.iconName("draw-coordinate-system"), db,
                                             Action::TOOL_DRAW_COORDINATE_SYSTEM);
    entries[Type::SPLINE] = Entry(_("Draw Spline"), icons.iconName("draw-spline"), db, Action::TOOL_DRAW_SPLINE);
    entries[Type::SHAPE_RECOGNIZER] =
            Entry(_("Stroke recognizer"), icons.iconName("shape-recognizer"), db, Action::TOOL_DRAW_SHAPE_RECOGNIZER);
    return res;
}

DrawingTypeComboToolButton::Entry::Entry(std::string name, std::string icon, const ActionDatabase& db, Action a):
        name(std::move(name)),
        icon(std::move(icon)),
        gAction(db.getAction(a)),
        fullActionName(std::string("win.") + g_action_get_name(G_ACTION(gAction.get()))) {}

DrawingTypeComboToolButton::DrawingTypeComboToolButton(std::string id, IconNameHelper& icons, const ActionDatabase& db,
                                                       Control* control):
        AbstractToolItem(std::move(id), Category::TOOLS),
        entries(makeEntries(icons, db)),
        control(control),
        iconName(icons.iconName("combo-drawing-type")),
        description(_("Drawing Type Combo")) {}

DrawingTypeComboToolButton::~DrawingTypeComboToolButton() = default;

/// Data structure for callbacks
struct Data {
    GtkButton* button;
    GtkPopover* popover;
    std::shared_ptr<const EnumIndexedArray<DrawingTypeComboToolButton::Entry, DrawingTypeComboToolButton::Type>>
            entries;

    template <DrawingTypeComboToolButton::Type s>
    static void setProminentIconCallback(GObject* action, GParamSpec*, Data* self) {
        srb::util::GVariantSPtr state(g_action_get_state(G_ACTION(action)), srb::util::adopt);
        if (getGVariantValue<bool>(state.get())) {
            auto& e = (*self->entries)[s];
            gtk_button_set_icon_name(self->button, e.icon.c_str());
            gtk_widget_set_tooltip_text(GTK_WIDGET(self->button), e.name.c_str());
            gtk_actionable_set_action_name(GTK_ACTIONABLE(self->button), e.fullActionName.c_str());
        }
        gtk_popover_popdown(self->popover);
    }
};

auto DrawingTypeComboToolButton::createItem(bool horizontal) -> srb::util::WidgetSPtr {
    auto data = std::make_unique<Data>();
    data->entries = this->entries;
    auto aliveFlag = std::make_shared<std::atomic_bool>(true);
    srb::ext::SersifExtensionService* extSvcForCleanup = nullptr;
    std::weak_ptr<const std::atomic_bool> extLifetimeForCleanup;
    srb::ext::SersifExtensionService::ListenerId extListenerId = 0;

    {  // Create popover
        data->popover = GTK_POPOVER(gtk_popover_new());
        GtkBox* box = GTK_BOX(gtk_box_new(GTK_ORIENTATION_VERTICAL, 0));
        gtk_popover_set_child(data->popover, GTK_WIDGET(box));
        gtk_widget_add_css_class(GTK_WIDGET(data->popover), "toolbar");

        for (const Entry& t: *this->entries) {
            gtk_box_append(box, createPopoverEntry(t));
        }

        // Dynamic container for extension shapes (populated live whenever popover opens)
        GtkWidget* extScroll = gtk_scrolled_window_new(nullptr, nullptr);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(extScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(extScroll), 280);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(extScroll), TRUE);
        GtkWidget* extShapesBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_container_add(GTK_CONTAINER(extScroll), extShapesBox);
        gtk_box_append(box, extScroll);

        if (this->control) {
            struct ExtShapesCtx {
                Control* ctrl;
                GtkWidget* container;
                GtkWidget* scrollWrap;
                GtkPopover* pop;
            };
            auto* ctx = new ExtShapesCtx{this->control, extShapesBox, extScroll, data->popover};
            g_signal_connect_data(
                    data->popover, "show",
                    G_CALLBACK(+[](GtkWidget*, gpointer userData) {
                        auto* c = static_cast<ExtShapesCtx*>(userData);
                        GList* kids = gtk_container_get_children(GTK_CONTAINER(c->container));
                        for (GList* l = kids; l != nullptr; l = l->next) {
                            gtk_widget_destroy(GTK_WIDGET(l->data));
                        }
                        g_list_free(kids);

                        auto* extSvc = c->ctrl ? c->ctrl->getExtensionService() : nullptr;
                        if (!extSvc) {
                            gtk_widget_hide(c->scrollWrap);
                            return;
                        }
                        const auto shapes = extSvc->getLegacyShapesMenuContributions();
                        if (shapes.empty()) {
                            gtk_widget_hide(c->scrollWrap);
                            return;
                        }

                        std::string locale = "en";
                        if (c->ctrl->getSettings() && !c->ctrl->getSettings()->getPreferredLocale().empty()) {
                            locale = c->ctrl->getSettings()->getPreferredLocale();
                        }

                        gtk_box_append(GTK_BOX(c->container), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
                        GtkWidget* hdr = gtk_label_new(_("Extension Shapes"));
                        gtk_label_set_xalign(GTK_LABEL(hdr), 0.0f);
                        gtk_widget_set_margin_start(hdr, 8);
                        gtk_widget_set_margin_top(hdr, 4);
                        gtk_widget_set_margin_bottom(hdr, 2);
                        gtk_widget_add_css_class(hdr, "dim-label");
                        gtk_box_append(GTK_BOX(c->container), hdr);

                        for (const auto& item: shapes) {
                            const std::string lbl = item.spec.label.resolve(locale);
                            GtkWidget* btn = gtk_button_new();
                            gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
                            gtk_widget_set_can_focus(btn, FALSE);
                            GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
                            GtkWidget* ico = nullptr;
                            if (!item.spec.icon.empty()) {
                                if (auto icoPath = srb::ext::resolveSafeExtensionAssetPath(item.installDir,
                                                                                            item.spec.icon);
                                    icoPath && fs::exists(*icoPath)) {
                                    GError* err = nullptr;
                                    const auto u8 = icoPath->u8string();
                                    const std::string pStr(reinterpret_cast<const char*>(u8.data()), u8.size());
                                    if (GdkPixbuf* pb =
                                                gdk_pixbuf_new_from_file_at_scale(pStr.c_str(), 18, 18, TRUE, &err)) {
                                        ico = gtk_image_new_from_pixbuf(pb);
                                        g_object_unref(pb);
                                    }
                                    if (err) {
                                        g_error_free(err);
                                    }
                                }
                            }
                            if (!ico) {
                                ico = gtk_image_new_from_icon_name("sersif-act-extensions",
                                                                   GTK_ICON_SIZE_SMALL_TOOLBAR);
                            }
                            gtk_box_append(GTK_BOX(row), ico);
                            GtkWidget* txt = gtk_label_new(lbl.c_str());
                            gtk_label_set_xalign(GTK_LABEL(txt), 0.0f);
                            gtk_box_append(GTK_BOX(row), txt);
                            gtk_button_set_child(GTK_BUTTON(btn), row);

                            struct ClickShapeCtx {
                                srb::ext::SersifExtensionService* svc;
                                std::string extId;
                                srb::ext::ShapeContribution spec;
                                GtkPopover* pop;
                            };
                            g_signal_connect_data(
                                    btn, "clicked",
                                    G_CALLBACK(+[](GtkButton*, gpointer d) {
                                        auto* sc = static_cast<ClickShapeCtx*>(d);
                                        gtk_popover_popdown(sc->pop);
                                        if (!sc->spec.webviewEntry.empty()) {
                                            (void)sc->svc->openShapeWebview(sc->extId, sc->spec);
                                        } else if (!sc->spec.asset.empty()) {
                                            (void)sc->svc->insertShapeAsset(sc->extId, sc->spec);
                                        } else if (!sc->spec.command.empty()) {
                                            (void)sc->svc->executeCommand(sc->extId, sc->spec.command);
                                        }
                                    }),
                                    new ClickShapeCtx{extSvc, item.extensionId, item.spec, c->pop},
                                    +[](gpointer d, GClosure*) { delete static_cast<ClickShapeCtx*>(d); },
                                    GConnectFlags(0));
                            gtk_box_append(GTK_BOX(c->container), btn);
                        }
                        gtk_widget_show_all(c->scrollWrap);
                    }),
                    ctx, +[](gpointer d, GClosure*) { delete static_cast<ExtShapesCtx*>(d); }, GConnectFlags(0));

            if (auto* extSvc = this->control->getExtensionService()) {
                GtkWidget* popWidget = GTK_WIDGET(data->popover);
                extSvcForCleanup = extSvc;
                extLifetimeForCleanup = extSvc->getLifetimeToken();
                extListenerId = extSvc->addChangeListener([aliveFlag, popWidget]() {
                    struct IdleRefresh {
                        std::shared_ptr<std::atomic_bool> alive;
                        GtkWidget* pop;
                    };
                    g_idle_add(
                            +[](gpointer d) -> gboolean {
                                std::unique_ptr<IdleRefresh> r(static_cast<IdleRefresh*>(d));
                                if (r->alive && r->alive->load() && r->pop && GTK_IS_WIDGET(r->pop) &&
                                    gtk_widget_get_visible(r->pop)) {
                                    g_signal_emit_by_name(r->pop, "show");
                                }
                                return G_SOURCE_REMOVE;
                            },
                            new IdleRefresh{aliveFlag, popWidget});
                });
            }
        }

        gtk_widget_show_all(GTK_WIDGET(box));
    }

    {  // Create prominent button
        GtkWidget* btn = gtk_toggle_button_new();
        data->button = GTK_BUTTON(btn);

        gtk_widget_set_can_focus(btn, false);  // todo(gtk4) not necessary anymore

        auto it = std::find_if(entries->begin(), entries->end(), [](auto& e) {
            srb::util::GVariantSPtr state(g_action_get_state(G_ACTION(e.gAction.get())), srb::util::adopt);
            return getGVariantValue<bool>(state.get());
        });
        const Entry& e = it == entries->end() ? (*entries)[Type::RECTANGLE] : *it;  // Select an entry by default
        gtk_actionable_set_action_name(GTK_ACTIONABLE(btn), e.fullActionName.data());
        gtk_button_set_icon_name(GTK_BUTTON(btn), e.icon.c_str());
        gtk_widget_set_tooltip_text(btn, e.name.c_str());
    }

    // Create item
    GtkMenuButton* menubutton = GTK_MENU_BUTTON(gtk_menu_button_new());
    gtk_widget_set_can_focus(GTK_WIDGET(menubutton), false);  // todo(gtk4) not necessary anymore
    gtk_menu_button_set_popover(menubutton, GTK_WIDGET(data->popover));
    gtk_menu_button_set_direction(menubutton,
                                  horizontal ? GTK_ARROW_DOWN : GTK_ARROW_RIGHT);  // TODO: fix directions

    GtkBox* box = GTK_BOX(gtk_box_new(horizontal ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL, 0));
    gtk_box_append(box, GTK_WIDGET(data->button));
    gtk_box_append(box, GTK_WIDGET(menubutton));

    auto item = srb::util::WidgetSPtr(GTK_WIDGET(box), srb::util::adopt);

    /// change the prominent icon when selecting an entry (by any means)
    g_signal_connect((*entries)[Type::RECTANGLE].gAction.get(), "notify::state",
                     srb::util::wrap_for_g_callback_v<Data::setProminentIconCallback<Type::RECTANGLE>>, data.get());
    g_signal_connect((*entries)[Type::ELLIPSE].gAction.get(), "notify::state",
                     srb::util::wrap_for_g_callback_v<Data::setProminentIconCallback<Type::ELLIPSE>>, data.get());
    g_signal_connect((*entries)[Type::ARROW].gAction.get(), "notify::state",
                     srb::util::wrap_for_g_callback_v<Data::setProminentIconCallback<Type::ARROW>>, data.get());
    g_signal_connect((*entries)[Type::DOUBLE_ARROW].gAction.get(), "notify::state",
                     srb::util::wrap_for_g_callback_v<Data::setProminentIconCallback<Type::DOUBLE_ARROW>>, data.get());
    g_signal_connect((*entries)[Type::LINE].gAction.get(), "notify::state",
                     srb::util::wrap_for_g_callback_v<Data::setProminentIconCallback<Type::LINE>>, data.get());
    g_signal_connect((*entries)[Type::COORDINATE_SYSTEM].gAction.get(), "notify::state",
                     srb::util::wrap_for_g_callback_v<Data::setProminentIconCallback<Type::COORDINATE_SYSTEM>>,
                     data.get());
    g_signal_connect((*entries)[Type::SPLINE].gAction.get(), "notify::state",
                     srb::util::wrap_for_g_callback_v<Data::setProminentIconCallback<Type::SPLINE>>, data.get());
    g_signal_connect((*entries)[Type::SHAPE_RECOGNIZER].gAction.get(), "notify::state",
                     srb::util::wrap_for_g_callback_v<Data::setProminentIconCallback<Type::SHAPE_RECOGNIZER>>,
                     data.get());

    // Disconnect the signal and destroy *data if the widget is destroyed
    struct WeakCleanup {
        Data* data;
        std::shared_ptr<std::atomic_bool> alive;
        srb::ext::SersifExtensionService* extSvc = nullptr;
        std::weak_ptr<const std::atomic_bool> extLifetime;
        srb::ext::SersifExtensionService::ListenerId extListenerId = 0;
    };
    g_object_weak_ref(
            G_OBJECT(item.get()),
            +[](gpointer d, GObject*) {
                auto* wc = static_cast<WeakCleanup*>(d);
                if (wc->alive) {
                    wc->alive->store(false);
                }
                if (wc->extListenerId != 0 && wc->extSvc) {
                    if (auto tok = wc->extLifetime.lock(); tok && tok->load()) {
                        wc->extSvc->removeChangeListener(wc->extListenerId);
                    }
                    wc->extListenerId = 0;
                }
                Data* data = wc->data;
                g_signal_handlers_disconnect_by_data((*data->entries)[Type::RECTANGLE].gAction.get(), data);
                g_signal_handlers_disconnect_by_data((*data->entries)[Type::ELLIPSE].gAction.get(), data);
                g_signal_handlers_disconnect_by_data((*data->entries)[Type::ARROW].gAction.get(), data);
                g_signal_handlers_disconnect_by_data((*data->entries)[Type::DOUBLE_ARROW].gAction.get(), data);
                g_signal_handlers_disconnect_by_data((*data->entries)[Type::LINE].gAction.get(), data);
                g_signal_handlers_disconnect_by_data((*data->entries)[Type::COORDINATE_SYSTEM].gAction.get(), data);
                g_signal_handlers_disconnect_by_data((*data->entries)[Type::SPLINE].gAction.get(), data);
                g_signal_handlers_disconnect_by_data((*data->entries)[Type::SHAPE_RECOGNIZER].gAction.get(), data);
                delete data;
                delete wc;
            },
            new WeakCleanup{data.release(), aliveFlag, extSvcForCleanup, extLifetimeForCleanup, extListenerId});

    return item;
}

auto DrawingTypeComboToolButton::getToolDisplayName() const -> std::string { return this->description; }

auto DrawingTypeComboToolButton::getNewToolIcon() const -> GtkWidget* {
    return gtk_image_new_from_icon_name(iconName.c_str(), GTK_ICON_SIZE_SMALL_TOOLBAR);
}
