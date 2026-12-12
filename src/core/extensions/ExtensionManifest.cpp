#include "ExtensionManifest.h"

#include <algorithm>
#include <cctype>
#include <fstream>

#include "util/ZipArchiveExtractor.h"

namespace srb::ext {

namespace {

std::string normalizeLocaleKey(std::string_view locale) {
    std::string out;
    out.reserve(locale.size());
    for (char c: locale) {
        if (c == '-') {
            out.push_back('_');
        } else {
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        }
    }
    return out;
}

std::vector<std::string> parseStringArray(const srb::json::JsonValue* val) {
    std::vector<std::string> out;
    if (!val || !val->isArray()) {
        return out;
    }
    for (const auto& item: val->asArray()) {
        if (item.isString()) {
            out.push_back(item.asString());
        }
    }
    return out;
}

bool parseRuntimeKind(std::string_view s, RuntimeKind& out) noexcept {
    if (s == "zero-code" || s.empty()) {
        out = RuntimeKind::ZeroCode;
        return true;
    }
    if (s == "native") {
        out = RuntimeKind::Native;
        return true;
    }
    if (s == "script") {
        out = RuntimeKind::Script;
        return true;
    }
    if (s == "wasm") {
        out = RuntimeKind::Wasm;
        return true;
    }
    if (s == "legacy-lua") {
        out = RuntimeKind::LegacyLua;
        return true;
    }
    return false;
}

bool isValidTargetPlatform(std::string_view tp) noexcept {
    return tp == "universal" || tp == "win32-x64" || tp == "win32-arm64" || tp == "linux-x64" || tp == "linux-arm64" ||
           tp == "darwin-x64" || tp == "darwin-arm64";
}

bool validateRelPathOrEmpty(std::string_view p) noexcept {
    return p.empty() || srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath(p);
}

bool validateWebviewEntryOrEmpty(std::string_view p) noexcept {
    if (p.empty()) {
        return true;
    }
    const size_t q = p.find('?');
    const size_t h = p.find('#');
    const size_t cut = std::min(q, h);
    const std::string_view base = (cut == std::string_view::npos) ? p : p.substr(0, cut);
    if (base.empty()) {
        return false;
    }
    return srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath(base);
}

std::string normalizeInspectorMode(std::string mode) {
    if (mode == "3d" || mode == "controls" || mode == "studio" || mode == "none") {
        return mode;
    }
    return {};
}

// Non-Turing-complete boolean expression parser for `when` clauses
class WhenParser {
public:
    WhenParser(std::string_view src, const std::map<std::string, srb::json::JsonValue, std::less<>>& ctx):
            input(src), context(ctx) {}

    bool evaluate(bool& ok) {
        if (input.size() > 256) {
            ok = false;
            return false;
        }
        skipWs();
        if (pos >= input.size()) {
            ok = true;
            return true;  // empty `when` means always true
        }
        const bool res = parseOr(0, ok);
        skipWs();
        if (!ok || pos != input.size()) {
            ok = false;
            return false;
        }
        return res;
    }

private:
    void skipWs() {
        while (pos < input.size() && std::isspace(static_cast<unsigned char>(input[pos]))) {
            ++pos;
        }
    }

    bool parseOr(int depth, bool& ok) {
        if (depth > 8) {
            ok = false;
            return false;
        }
        bool lhs = parseAnd(depth + 1, ok);
        if (!ok) {
            return false;
        }
        for (;;) {
            skipWs();
            if (input.substr(pos, 2) == "||") {
                pos += 2;
                const bool rhs = parseAnd(depth + 1, ok);
                if (!ok) {
                    return false;
                }
                lhs = lhs || rhs;
            } else {
                break;
            }
        }
        return lhs;
    }

    bool parseAnd(int depth, bool& ok) {
        if (depth > 8) {
            ok = false;
            return false;
        }
        bool lhs = parseNot(depth + 1, ok);
        if (!ok) {
            return false;
        }
        for (;;) {
            skipWs();
            if (input.substr(pos, 2) == "&&") {
                pos += 2;
                const bool rhs = parseNot(depth + 1, ok);
                if (!ok) {
                    return false;
                }
                lhs = lhs && rhs;
            } else {
                break;
            }
        }
        return lhs;
    }

    bool parseNot(int depth, bool& ok) {
        if (depth > 8) {
            ok = false;
            return false;
        }
        skipWs();
        if (pos < input.size() && input[pos] == '!' && input.substr(pos, 2) != "!=") {
            ++pos;
            const bool val = parseNot(depth + 1, ok);
            return ok ? !val : false;
        }
        return parsePrimary(depth + 1, ok);
    }

    srb::json::JsonValue readAtom(bool& ok) {
        skipWs();
        if (pos >= input.size()) {
            ok = false;
            return {};
        }
        // Quoted string literal
        if (input[pos] == '\'' || input[pos] == '"') {
            const char q = input[pos++];
            std::string s;
            while (pos < input.size() && input[pos] != q) {
                s.push_back(input[pos++]);
            }
            if (pos >= input.size()) {
                ok = false;
                return {};
            }
            ++pos;
            return srb::json::JsonValue(std::move(s));
        }
        // Number literal
        if (input[pos] == '-' || std::isdigit(static_cast<unsigned char>(input[pos]))) {
            const size_t start = pos;
            if (input[pos] == '-') {
                ++pos;
            }
            while (pos < input.size() && (std::isdigit(static_cast<unsigned char>(input[pos])) || input[pos] == '.')) {
                ++pos;
            }
            const std::string tok(input.substr(start, pos - start));
            char* endp = nullptr;
            const double dv = std::strtod(tok.c_str(), &endp);
            if (endp != tok.c_str() + tok.size()) {
                ok = false;
                return {};
            }
            return srb::json::JsonValue(dv);
        }
        // Identifier or boolean keyword
        const size_t start = pos;
        while (pos < input.size()) {
            const char c = input[pos];
            if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '$') {
                ++pos;
            } else {
                break;
            }
        }
        if (pos == start) {
            ok = false;
            return {};
        }
        const std::string_view ident = input.substr(start, pos - start);
        if (ident == "true") {
            return srb::json::JsonValue(true);
        }
        if (ident == "false") {
            return srb::json::JsonValue(false);
        }
        auto it = context.find(ident);
        if (it != context.end()) {
            return it->second;
        }
        return srb::json::JsonValue(false);
    }

    static bool isTruthy(const srb::json::JsonValue& v) noexcept {
        switch (v.type()) {
            case srb::json::JsonValue::Type::Null:
                return false;
            case srb::json::JsonValue::Type::Bool:
                return v.asBool();
            case srb::json::JsonValue::Type::Int:
                return v.asInt() != 0;
            case srb::json::JsonValue::Type::Double:
                return v.asDouble() != 0.0;
            case srb::json::JsonValue::Type::String:
                return !v.asString().empty();
            case srb::json::JsonValue::Type::Array:
                return !v.asArray().empty();
            case srb::json::JsonValue::Type::Object:
                return !v.asObject().empty();
        }
        return false;
    }

    bool parsePrimary(int depth, bool& ok) {
        if (depth > 8) {
            ok = false;
            return false;
        }
        skipWs();
        if (pos < input.size() && input[pos] == '(') {
            ++pos;
            const bool inner = parseOr(depth + 1, ok);
            skipWs();
            if (!ok || pos >= input.size() || input[pos] != ')') {
                ok = false;
                return false;
            }
            ++pos;
            return inner;
        }

        const auto lhs = readAtom(ok);
        if (!ok) {
            return false;
        }
        skipWs();

        std::string_view op;
        if (input.substr(pos, 2) == "==" || input.substr(pos, 2) == "!=" || input.substr(pos, 2) == "<=" ||
            input.substr(pos, 2) == ">=") {
            op = input.substr(pos, 2);
            pos += 2;
        } else if (pos < input.size() && (input[pos] == '<' || input[pos] == '>')) {
            op = input.substr(pos, 1);
            pos += 1;
        }

        if (op.empty()) {
            return isTruthy(lhs);
        }

        const auto rhs = readAtom(ok);
        if (!ok) {
            return false;
        }

        if (lhs.isNumber() && rhs.isNumber()) {
            const double a = lhs.asDouble();
            const double b = rhs.asDouble();
            if (op == "==") return a == b;
            if (op == "!=") return a != b;
            if (op == "<") return a < b;
            if (op == "<=") return a <= b;
            if (op == ">") return a > b;
            if (op == ">=") return a >= b;
        }
        if (op == "==") {
            return lhs == rhs;
        }
        if (op == "!=") {
            return lhs != rhs;
        }
        return false;
    }

    std::string_view input;
    const std::map<std::string, srb::json::JsonValue, std::less<>>& context;
    size_t pos = 0;
};

}  // namespace

std::string LocalizedText::resolve(std::string_view locale) const {
    if (translations.empty()) {
        return {};
    }
    if (!locale.empty()) {
        const std::string norm = normalizeLocaleKey(locale);
        if (auto it = translations.find(norm); it != translations.end() && !it->second.empty()) {
            return it->second;
        }
        // Try primary language subtag (e.g. "ar_MA" -> "ar")
        const size_t sep = norm.find('_');
        if (sep != std::string::npos) {
            const std::string base = norm.substr(0, sep);
            if (auto it = translations.find(base); it != translations.end() && !it->second.empty()) {
                return it->second;
            }
        }
    }
    if (auto it = translations.find("en"); it != translations.end() && !it->second.empty()) {
        return it->second;
    }
    return translations.begin()->second;
}

LocalizedText LocalizedText::fromJson(const srb::json::JsonValue* val, std::string_view fallback) {
    LocalizedText out;
    if (!val) {
        if (!fallback.empty()) {
            out.translations["en"] = std::string(fallback);
        }
        return out;
    }
    if (val->isString()) {
        out.translations["en"] = val->asString();
        return out;
    }
    if (val->isObject()) {
        for (const auto& [k, v]: val->asObject()) {
            if (v.isString() && !v.asString().empty()) {
                out.translations[normalizeLocaleKey(k)] = v.asString();
            }
        }
    }
    if (out.empty() && !fallback.empty()) {
        out.translations["en"] = std::string(fallback);
    }
    return out;
}

std::set<std::string> ExtensionManifest::allActivationEvents() const {
    std::set<std::string> events(activationEvents.begin(), activationEvents.end());
    for (const auto& sh: contributes.shapesMenu) {
        events.insert("onShape:" + sh.id);
        if (!sh.command.empty()) {
            events.insert("onCommand:" + sh.command);
        }
    }
    for (const auto& tb: contributes.toolbarTools) {
        events.insert("onToolbarTool:" + tb.id);
        if (!tb.command.empty()) {
            events.insert("onCommand:" + tb.command);
        }
    }
    for (const auto& sa: contributes.selectionBarActions) {
        events.insert("onSelectionAction:" + sa.id);
        if (!sa.command.empty()) {
            events.insert("onCommand:" + sa.command);
        }
    }
    for (const auto& pa: contributes.pdfDockActions) {
        events.insert("onPdfDockAction:" + pa.id);
        if (!pa.command.empty()) {
            events.insert("onCommand:" + pa.command);
        }
    }
    for (const auto& sp: contributes.sidePanels) {
        events.insert("onView:" + sp.id);
    }
    for (const auto& cmd: contributes.commandPalette) {
        if (!cmd.command.empty()) {
            events.insert("onCommand:" + cmd.command);
        }
    }
    return events;
}

std::string_view getHostTargetPlatform() noexcept {
#if defined(_WIN32)
#if defined(__aarch64__) || defined(_M_ARM64)
    return "win32-arm64";
#else
    return "win32-x64";
#endif
#elif defined(__APPLE__)
#if defined(__aarch64__) || defined(__arm64__)
    return "darwin-arm64";
#else
    return "darwin-x64";
#endif
#else
#if defined(__aarch64__) || defined(__arm64__)
    return "linux-arm64";
#else
    return "linux-x64";
#endif
#endif
}

bool isPlatformCompatible(std::string_view targetPlatform, std::string_view hostPlatform) noexcept {
    return targetPlatform == "universal" || targetPlatform == hostPlatform;
}

bool isValidExtensionId(std::string_view id) noexcept {
    if (id.size() < 3 || id.size() > 96) {
        return false;
    }
    const size_t dot = id.find('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 >= id.size()) {
        return false;
    }
    for (char c: id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
        if (!ok) {
            return false;
        }
    }
    if (id.find("..") != std::string_view::npos) {
        return false;
    }
    return true;
}

std::string makeCanonicalCommandId(std::string_view extId, std::string_view localCommand) {
    const std::string prefix = "ext." + std::string(extId) + ".";
    if (localCommand.rfind(prefix, 0) == 0) {
        return std::string(localCommand);
    }
    return prefix + std::string(localCommand);
}

std::optional<fs::path> resolveSafeExtensionAssetPath(const fs::path& installDir, std::string_view relPath) {
    if (installDir.empty() || !srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath(relPath)) {
        return std::nullopt;
    }
    std::error_code ec;
    const fs::path canonRoot = fs::weakly_canonical(installDir, ec);
    if (ec) {
        return std::nullopt;
    }
    const fs::path rel = fs::path(std::u8string(reinterpret_cast<const char8_t*>(relPath.data()), relPath.size()));
    const fs::path target = fs::weakly_canonical(canonRoot / rel, ec);
    if (ec) {
        return std::nullopt;
    }
    auto rIt = canonRoot.begin();
    auto tIt = target.begin();
    for (; rIt != canonRoot.end(); ++rIt, ++tIt) {
        if (tIt == target.end() || *rIt != *tIt) {
            return std::nullopt;
        }
    }
    return target;
}

ManifestParseResult parseExtensionManifest(std::string_view jsonText) {
    ManifestParseResult res;
    const auto parsed = srb::json::parse(jsonText);
    if (!parsed.ok() || !parsed.value->isObject()) {
        res.error = parsed.ok() ? "extension.json root must be a JSON object" : parsed.error;
        return res;
    }
    const auto& root = *parsed.value;

    ExtensionManifest m;
    m.schemaVersion = static_cast<int>(root.getInt("schemaVersion", 1));
    if (m.schemaVersion != 1) {
        res.error = "Unsupported extension schemaVersion";
        return res;
    }

    m.id = root.getString("id");
    if (!isValidExtensionId(m.id)) {
        res.error = "Invalid or missing extension id (must be lowercase publisher.name)";
        return res;
    }

    const size_t dot = m.id.find('.');
    m.publisher = root.getString("publisher", m.id.substr(0, dot));
    m.name = root.getString("name", m.id.substr(dot + 1));
    m.displayName = LocalizedText::fromJson(root.find("displayName"), m.name);
    m.summary = LocalizedText::fromJson(root.find("summary"));
    m.version = root.getString("version");
    if (m.version.empty()) {
        res.error = "Missing extension version";
        return res;
    }
    m.minSersifVersion = root.getString("minSersifVersion", "1.0.0");
    m.targetPlatform = root.getString("targetPlatform", "universal");
    if (!isValidTargetPlatform(m.targetPlatform)) {
        res.error = "Unsupported targetPlatform: " + m.targetPlatform;
        return res;
    }

    if (const auto* rt = root.find("runtime"); rt && rt->isObject()) {
        if (!parseRuntimeKind(rt->getString("kind", "zero-code"), m.runtime.kind)) {
            res.error = "Unsupported runtime.kind";
            return res;
        }
        m.runtime.command = rt->getString("command");
        m.runtime.args = parseStringArray(rt->find("args"));
        if (m.runtime.kind == RuntimeKind::Native && !validateRelPathOrEmpty(m.runtime.command)) {
            res.error = "Unsafe relative path in runtime.command";
            return res;
        }
    }

    m.license = root.getString("license", "UNKNOWN");
    m.attribution = root.getString("attribution");
    m.homepage = root.getString("homepage");
    m.repository = root.getString("repository");
    m.readme = root.getString("readme", "README.md");
    if (!validateRelPathOrEmpty(m.readme)) {
        res.error = "Unsafe relative path in readme";
        return res;
    }
    m.changelog = root.getString("changelog", "CHANGELOG.md");
    if (!validateRelPathOrEmpty(m.changelog)) {
        res.error = "Unsafe relative path in changelog";
        return res;
    }
    m.verifiedPublisher = root.getBool("verifiedPublisher", false);
    m.categories = parseStringArray(root.find("categories"));
    m.keywords = parseStringArray(root.find("keywords"));
    m.icon = root.getString("icon");
    if (!validateRelPathOrEmpty(m.icon)) {
        res.error = "Unsafe relative path in icon";
        return res;
    }

    if (const auto* caps = root.find("capabilities"); caps && caps->isObject()) {
        m.capabilities.network = caps->getString("network", "none");
        m.capabilities.filesystem = caps->getString("filesystem", "package-read-only");
        m.capabilities.boardWrite = parseStringArray(caps->find("boardWrite"));
        m.capabilities.clipboard = caps->getBool("clipboard", false);
    }

    m.activationEvents = parseStringArray(root.find("activationEvents"));

    if (const auto* c = root.find("contributes"); c && c->isObject()) {
        if (const auto* shapes = c->find("shapesMenu"); shapes && shapes->isArray()) {
            for (const auto& item: shapes->asArray()) {
                if (!item.isObject()) {
                    continue;
                }
                ShapeContribution sh;
                sh.id = item.getString("id");
                sh.label = LocalizedText::fromJson(item.find("label"), sh.id);
                sh.icon = item.getString("icon");
                sh.asset = item.getString("asset");
                sh.webviewEntry = item.getString("webviewEntry");
                sh.inspectorMode = normalizeInspectorMode(item.getString("inspectorMode"));
                sh.fillCanvas = item.getBool("fillCanvas", false);
                sh.command = item.getString("command");
                sh.group = item.getString("group", m.name);
                sh.hasCustomDimensions = item.contains("defaultWidth") || item.contains("defaultHeight");
                sh.defaultWidth = item.getDouble("defaultWidth", 180.0);
                sh.defaultHeight = item.getDouble("defaultHeight", 180.0);
                if (const auto* legacyVal = item.find("showInLegacyMenu"); legacyVal && legacyVal->isBool()) {
                    sh.showInLegacyMenu = legacyVal->asBool();
                    sh.hasExplicitShowInLegacyMenu = true;
                }
                if (!validateWebviewEntryOrEmpty(sh.webviewEntry)) {
                    res.error = "Unsafe relative path in shapesMenu webviewEntry";
                    return res;
                }
                if (!sh.id.empty() && validateRelPathOrEmpty(sh.icon) && validateRelPathOrEmpty(sh.asset)) {
                    m.contributes.shapesMenu.push_back(std::move(sh));
                }
            }
        }
        if (const auto* tools = c->find("toolbarTools"); tools && tools->isArray()) {
            for (const auto& item: tools->asArray()) {
                if (!item.isObject()) {
                    continue;
                }
                ToolbarToolContribution tb;
                tb.id = item.getString("id");
                tb.label = LocalizedText::fromJson(item.find("label"), tb.id);
                tb.description = LocalizedText::fromJson(item.find("description"));
                tb.icon = item.getString("icon");
                tb.defaultToolbar = item.getString("defaultToolbar", "toolbarTop2");
                tb.defaultExcluded = item.getBool("defaultExcluded", false);
                tb.command = item.getString("command");
                if (!tb.id.empty() && validateRelPathOrEmpty(tb.icon)) {
                    m.contributes.toolbarTools.push_back(std::move(tb));
                }
            }
        }
        if (const auto* sels = c->find("selectionBarActions"); sels && sels->isArray()) {
            for (const auto& item: sels->asArray()) {
                if (!item.isObject()) {
                    continue;
                }
                SelectionActionContribution sa;
                sa.id = item.getString("id");
                sa.tooltip = LocalizedText::fromJson(item.find("tooltip"), sa.id);
                sa.icon = item.getString("icon");
                sa.command = item.getString("command");
                sa.when = item.getString("when");
                if (!sa.id.empty() && validateRelPathOrEmpty(sa.icon)) {
                    m.contributes.selectionBarActions.push_back(std::move(sa));
                }
            }
        }
        if (const auto* pdfs = c->find("pdfDockActions"); pdfs && pdfs->isArray()) {
            for (const auto& item: pdfs->asArray()) {
                if (!item.isObject()) {
                    continue;
                }
                PdfDockActionContribution pa;
                pa.id = item.getString("id");
                pa.location = item.getString("location", "dockHeader");
                pa.label = LocalizedText::fromJson(item.find("label"), pa.id);
                pa.icon = item.getString("icon");
                pa.command = item.getString("command");
                pa.when = item.getString("when");
                if (!pa.id.empty() && validateRelPathOrEmpty(pa.icon)) {
                    m.contributes.pdfDockActions.push_back(std::move(pa));
                }
            }
        }
        if (const auto* panels = c->find("sidePanels"); panels && panels->isArray()) {
            for (const auto& item: panels->asArray()) {
                if (!item.isObject()) {
                    continue;
                }
                SidePanelContribution sp;
                sp.id = item.getString("id");
                sp.title = LocalizedText::fromJson(item.find("title"), sp.id);
                sp.icon = item.getString("icon");
                sp.order = static_cast<int>(item.getInt("order", 100));
                sp.kind = item.getString("kind", "declarative");
                sp.entry = item.getString("entry");
                sp.retainContextWhenHidden = item.getBool("retainContextWhenHidden", false);
                sp.localResourceRoots = parseStringArray(item.find("localResourceRoots"));
                if (!sp.id.empty() && validateRelPathOrEmpty(sp.icon) && validateRelPathOrEmpty(sp.entry)) {
                    m.contributes.sidePanels.push_back(std::move(sp));
                }
            }
        }
        if (const auto* cmds = c->find("commandPalette"); cmds && cmds->isArray()) {
            for (const auto& item: cmds->asArray()) {
                if (!item.isObject()) {
                    continue;
                }
                CommandContribution cmd;
                cmd.command = item.getString("command");
                cmd.title = LocalizedText::fromJson(item.find("title"), cmd.command);
                cmd.category = item.getString("category", "Extensions");
                cmd.keybinding = item.getString("keybinding");
                cmd.webviewEntry = item.getString("webviewEntry");
                cmd.inspectorMode = normalizeInspectorMode(item.getString("inspectorMode"));
                cmd.fillCanvas = item.getBool("fillCanvas", false);
                cmd.action = item.getString("action");
                if (!validateWebviewEntryOrEmpty(cmd.webviewEntry)) {
                    res.error = "Unsafe relative path in commandPalette webviewEntry";
                    return res;
                }
                if (!cmd.command.empty()) {
                    m.contributes.commandPalette.push_back(std::move(cmd));
                }
            }
        }
        if (const auto* st = c->find("settings"); st && st->isObject()) {
            SettingsContribution sc;
            sc.title = LocalizedText::fromJson(st->find("title"), m.displayName.resolve("en"));
            if (const auto* props = st->find("properties"); props && props->isObject()) {
                for (const auto& [k, v]: props->asObject()) {
                    if (!v.isObject()) {
                        continue;
                    }
                    SettingPropertySpec p;
                    p.key = k;
                    p.type = v.getString("type", "string");
                    p.title = LocalizedText::fromJson(v.find("title"), k);
                    p.description = LocalizedText::fromJson(v.find("description"));
                    if (const auto* def = v.find("default")) {
                        p.defaultValue = *def;
                    }
                    p.enumValues = parseStringArray(v.find("enum"));
                    if (const auto* mn = v.find("minimum"); mn && mn->isNumber()) {
                        p.minimum = mn->asDouble();
                    }
                    if (const auto* mx = v.find("maximum"); mx && mx->isNumber()) {
                        p.maximum = mx->asDouble();
                    }
                    sc.properties.push_back(std::move(p));
                }
            }
            if (!sc.properties.empty()) {
                m.contributes.settings = std::move(sc);
            }
        }

        // Defer default showInLegacyMenu calculation until all contributes sections (including toolbarTools) are parsed
        for (auto& sh: m.contributes.shapesMenu) {
            if (!sh.hasExplicitShowInLegacyMenu) {
                sh.showInLegacyMenu = m.contributes.toolbarTools.empty();
            }
        }
    }

    res.manifest = std::move(m);
    return res;
}

ManifestParseResult parseExtensionManifestFile(const fs::path& manifestFile) {
    std::ifstream ifs(manifestFile, std::ios::binary);
    if (!ifs.is_open()) {
        return {std::nullopt, "Failed to open extension.json"};
    }
    std::string content;
    ifs.seekg(0, std::ios::end);
    const std::streamoff size = ifs.tellg();
    if (size > 0) {
        content.resize(static_cast<size_t>(size));
        ifs.seekg(0, std::ios::beg);
        ifs.read(content.data(), size);
        content.resize(static_cast<size_t>(ifs.gcount()));
    } else {
        ifs.clear();
        ifs.seekg(0, std::ios::beg);
        char buf[4096];
        while (ifs.read(buf, sizeof(buf)) || ifs.gcount() > 0) {
            content.append(buf, static_cast<size_t>(ifs.gcount()));
        }
    }
    auto res = parseExtensionManifest(content);
    if (res.ok()) {
        res.manifest->installDir = manifestFile.parent_path();
    }
    return res;
}

bool evaluateWhenExpression(std::string_view expr,
                            const std::map<std::string, srb::json::JsonValue, std::less<>>& context) {
    WhenParser parser(expr, context);
    bool ok = true;
    const bool result = parser.evaluate(ok);
    return ok && result;
}

}  // namespace srb::ext
