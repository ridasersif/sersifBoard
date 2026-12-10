#include "SrbPdfDocument.h"

#include <utility>  // for exchange, move

#include "pdf/base/SrbPdfDocumentInterface.h"    // for SrbPdfDocumentInterface
#include "pdf/base/SrbPdfPage.h"                 // for SrbPdfPageSPtr
#include "pdf/popplerapi/PopplerGlibDocument.h"  // for PopplerGlibDocument

#include "filesystem.h"  // for path

class SrbPdfBookmarkIterator;

SrbPdfDocument::SrbPdfDocument(): doc(new PopplerGlibDocument()) {}

SrbPdfDocument::SrbPdfDocument(std::unique_ptr<SrbPdfDocumentInterface> impl):
        doc(impl ? impl.release() : new PopplerGlibDocument()) {}

SrbPdfDocument::SrbPdfDocument(const SrbPdfDocument& other): doc(new PopplerGlibDocument()) {
    if (other.doc) {
        this->doc->assign(other.doc);
    }
}

SrbPdfDocument::SrbPdfDocument(SrbPdfDocument&& other) noexcept: doc(std::exchange(other.doc, nullptr)) {}

SrbPdfDocument::~SrbPdfDocument() {
    delete doc;
    doc = nullptr;
}

auto SrbPdfDocument::operator=(const SrbPdfDocument& other) -> SrbPdfDocument& {
    if (this == &other) {
        return *this;
    }
    if (!this->doc) {
        this->doc = new PopplerGlibDocument();
    }
    if (other.doc) {
        this->doc->assign(other.doc);
    } else {
        this->doc->reset();
    }
    return *this;
}

auto SrbPdfDocument::operator=(SrbPdfDocument&& other) noexcept -> SrbPdfDocument& {
    if (this != &other) {
        delete doc;
        doc = std::exchange(other.doc, nullptr);
    }
    return *this;
}

auto SrbPdfDocument::operator==(SrbPdfDocument& other) const -> bool {
    if (!this->doc || !other.doc) {
        return this->doc == other.doc;
    }
    return this->doc->equals(other.doc);
}

void SrbPdfDocument::assign(SrbPdfDocumentInterface* other) {
    if (!this->doc) {
        this->doc = new PopplerGlibDocument();
    }
    this->doc->assign(other);
}

auto SrbPdfDocument::equals(SrbPdfDocumentInterface* other) const -> bool {
    return this->doc ? this->doc->equals(other) : (other == nullptr);
}

auto SrbPdfDocument::save(fs::path const& file, GError** error) const -> bool {
    return doc ? doc->save(file, error) : false;
}

auto SrbPdfDocument::load(fs::path const& file, std::string password, GError** error) -> bool {
    if (!doc) {
        doc = new PopplerGlibDocument();
    }
    return doc->load(file, std::move(password), error);
}

auto SrbPdfDocument::load(std::unique_ptr<std::string> data, std::string password, GError** error) -> bool {
    if (!doc) {
        doc = new PopplerGlibDocument();
    }
    return doc->load(std::move(data), std::move(password), error);
}

auto SrbPdfDocument::isLoaded() const -> bool { return doc ? doc->isLoaded() : false; }

void SrbPdfDocument::reset() {
    if (doc) {
        doc->reset();
    }
}

auto SrbPdfDocument::getPage(size_t page) const -> SrbPdfPageSPtr { return doc ? doc->getPage(page) : nullptr; }

auto SrbPdfDocument::getPageCount() const -> size_t { return doc ? doc->getPageCount() : 0; }

auto SrbPdfDocument::getContentsIter() const -> SrbPdfBookmarkIterator* {
    return doc ? doc->getContentsIter() : nullptr;
}

auto SrbPdfDocument::cloneForWorker() const -> SrbPdfDocument {
    if (!doc) {
        return SrbPdfDocument();
    }
    return SrbPdfDocument(doc->cloneForWorker());
}
