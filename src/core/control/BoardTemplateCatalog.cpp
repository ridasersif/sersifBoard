#include "BoardTemplateCatalog.h"

#include "util/i18n.h"

const std::vector<BoardTemplateSpec>& BoardTemplateCatalog::getDefaultTemplates() {
    static const std::vector<BoardTemplateSpec> templates = {
            {
                    "greenboard",
                    _("Greenboard"),
                    _("Classic green chalkboard"),
                    PageTypeFormat::Plain,
                    "",
                    Color{0x074b38U},
                    Color{0xf8fafcU},
                    Color{0x34d399U},
            },
            {
                    "blackboard",
                    _("Blackboard"),
                    _("Dark slate chalkboard"),
                    PageTypeFormat::Plain,
                    "",
                    Color{0x1c1e22U},
                    Color{0xf8fafcU},
                    Color{0x94a3b8U},
            },
            {
                    "scientific-grid",
                    _("Scientific Grid"),
                    _("5mm engineering & math grid"),
                    PageTypeFormat::Graph,
                    "r1=14.17,bli=5,blw=1.1",
                    Color{0xffffffU},
                    Color{0x0f172aU},
                    Color{0x0284c7U},
            },
            {
                    "isometric-3d",
                    _("3D Isometric"),
                    _("Triangular 3D geometry grid"),
                    PageTypeFormat::IsoGraph,
                    "r1=13",
                    Color{0xffffffU},
                    Color{0x0f172aU},
                    Color{0x8b5cf6U},
            },
            {
                    "lined",
                    _("Lined"),
                    _("Ruled notebook with margin"),
                    PageTypeFormat::Lined,
                    "",
                    Color{0xffffffU},
                    Color{0x0f172aU},
                    Color{0xe11d48U},
            },
            {
                    "dotted",
                    _("Dotted"),
                    _("Minimal 5mm dot matrix"),
                    PageTypeFormat::Dotted,
                    "",
                    Color{0xffffffU},
                    Color{0x0f172aU},
                    Color{0x0d9488U},
            },
            {
                    "whiteboard",
                    _("Classic Whiteboard"),
                    _("Clean bright studio surface"),
                    PageTypeFormat::Plain,
                    "",
                    Color{0xf4f5f7U},
                    Color{0x0f172aU},
                    Color{0x3b82f6U},
            },
    };
    return templates;
}

std::optional<BoardTemplateSpec> BoardTemplateCatalog::findById(std::string_view id) {
    for (const auto& spec: getDefaultTemplates()) {
        if (spec.id == id) {
            return spec;
        }
    }
    return std::nullopt;
}
