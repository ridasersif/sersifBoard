#include "SrbPage.h"

#include <algorithm>  // for find, transform
#include <iterator>   // for back_insert_iterator, back_inserter, begin
#include <utility>    // for move

#include "model/Layer.h"     // for Layer, Layer::Index
#include "model/PageType.h"  // for PageType, PageTypeFormat, PageTypeForma...
#include "util/Assert.h"     // for srb_assert
#include "util/i18n.h"       // for _

#include "BackgroundImage.h"  // for BackgroundImage

SrbPage::SrbPage(double width, double height, bool suppressLayerCreation):
        width(width), height(height), bgType(PageTypeFormat::Lined) {
    if (!suppressLayerCreation) {
        // ensure at least one valid layer exists
        this->addLayer(new Layer());
        this->currentLayer = 1;
    }
}

SrbPage::~SrbPage() {
    for (Layer* l: this->layer) {
        delete l;
    }
    this->layer.clear();
}

SrbPage::SrbPage(SrbPage const& page):
        backgroundImage(page.backgroundImage),
        width(page.width),
        height(page.height),
        currentLayer(page.currentLayer),
        bgType(page.bgType),
        pdfBackgroundPage(page.pdfBackgroundPage),
        backgroundColor(page.backgroundColor) {
    this->layer.reserve(page.layer.size());
    std::transform(begin(page.layer), end(page.layer), std::back_inserter(this->layer),
                   [](auto* layer) { return layer->clone(); });
}

auto SrbPage::clone() -> SrbPage* { return new SrbPage(*this); }

void SrbPage::addLayer(Layer* layer) {
    this->layer.push_back(layer);
    this->currentLayer = npos;
}

void SrbPage::insertLayer(Layer* layer, Layer::Index index) {
    if (index >= this->layer.size()) {
        addLayer(layer);
        return;
    }

    this->layer.insert(std::next(this->layer.begin(), static_cast<ptrdiff_t>(index)), layer);
    this->currentLayer = index + 1;
}

void SrbPage::removeLayer(Layer* l) {
    if (auto it = std::find(layer.begin(), layer.end(), l); it != layer.end()) {
        this->layer.erase(it);
    }
    this->currentLayer = npos;
    // ensure at least one valid layer exists
    if (layer.empty()) {
        addLayer(new Layer());
    }
}

void SrbPage::setSelectedLayerId(Layer::Index id) { this->currentLayer = id; }

auto SrbPage::getLayers() -> std::vector<Layer*>& { return this->layer; }

auto SrbPage::getLayersView() const -> srb::util::PointerContainerView<std::vector<Layer*>> { return this->layer; }

auto SrbPage::getLayerCount() const -> Layer::Index { return this->layer.size(); }

/**
 * Layer ID 0 = Background, Layer ID 1 = Layer 1
 */
auto SrbPage::getSelectedLayerId() -> Layer::Index {
    if (this->currentLayer == npos) {
        this->currentLayer = this->layer.size();
    }

    return this->currentLayer;
}

void SrbPage::setLayerVisible(Layer::Index layerId, bool visible) {
    if (layerId == 0) {
        backgroundVisible = visible;
        return;
    }

    layerId--;
    if (layerId >= this->layer.size()) {
        return;
    }

    this->layer[layerId]->setVisible(visible);
}

auto SrbPage::isLayerVisible(Layer::Index layerId) const -> bool {
    if (layerId == 0) {
        return backgroundVisible;
    }

    layerId--;
    if (layerId >= this->layer.size()) {
        return false;
    }

    return this->layer[layerId]->isVisible();
}

void SrbPage::setBackgroundPdfPageNr(size_t page) {
    this->pdfBackgroundPage = page;
    this->bgType.format = PageTypeFormat::Pdf;
    this->bgType.config = "";
}

void SrbPage::setBackgroundColor(Color color) { this->backgroundColor = color; }

auto SrbPage::getBackgroundColor() const -> Color { return this->backgroundColor; }

void SrbPage::setSize(double width, double height) {
    this->width = width;
    this->height = height;
}

auto SrbPage::getWidth() const -> double { return this->width; }

auto SrbPage::getHeight() const -> double { return this->height; }

auto SrbPage::getPdfPageNr() const -> size_t { return this->pdfBackgroundPage; }

auto SrbPage::isAnnotated() const -> bool {
    for (Layer* l: this->layer) {
        if (l->isAnnotated()) {
            return true;
        }
    }
    return false;
}

void SrbPage::setBackgroundType(const PageType& bgType) {
    this->bgType = bgType;

    if (!bgType.isPdfPage()) {
        this->pdfBackgroundPage = npos;
    }
    if (!bgType.isImagePage()) {
        this->backgroundImage.free();
    }
}

auto SrbPage::getBackgroundType() const -> const PageType& { return this->bgType; }

auto SrbPage::getBackgroundImage() -> BackgroundImage& { return this->backgroundImage; }
auto SrbPage::getBackgroundImage() const -> const BackgroundImage& { return this->backgroundImage; }

void SrbPage::setBackgroundImage(BackgroundImage img) { this->backgroundImage = std::move(img); }

auto SrbPage::getSelectedLayer() -> Layer* {
    srb_assert(!layer.empty());
    size_t layer = getSelectedLayerId();

    if (layer > 0) {
        layer--;
    }

    return this->layer[layer];
}

auto SrbPage::getBackgroundName() const -> std::string { return backgroundName.value_or(_("Background")); }

auto SrbPage::backgroundHasName() const -> bool { return backgroundName.has_value(); }

void SrbPage::setBackgroundName(const std::string& newName) { backgroundName = newName; }

auto SrbPage::getHighlighterOperator() const -> cairo_operator_t {
    const auto& bgType = this->getBackgroundType();

    // PDF and Image backgrounds default to light-canvas blending
    return bgType.isSpecial() ? CAIRO_OPERATOR_MULTIPLY : this->getBackgroundColor().getHighlighterOperator();
}
