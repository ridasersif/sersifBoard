#include "SrbPdfDocument.h"

#include "pdf/base/SrbPdfDocumentInterface.h"    // for SrbPdfDocumentInterface
#include "pdf/base/SrbPdfPage.h"                 // for SrbPdfPageSPtr
#include "pdf/popplerapi/PopplerGlibDocument.h"  // for PopplerGlibDocument

#include "filesystem.h"  // for path

class SrbPdfBookmarkIterator;

SrbPdfDocument::SrbPdfDocument(): doc(new PopplerGlibDocument()) {}

SrbPdfDocument::SrbPdfDocument(const SrbPdfDocument& doc): doc(new PopplerGlibDocument()) {
    this->doc->assign(doc.doc);
}

SrbPdfDocument::~SrbPdfDocument() {
    delete doc;
    doc = nullptr;
}

auto SrbPdfDocument::operator=(const SrbPdfDocument& doc) -> SrbPdfDocument& {
    this->doc->assign(doc.doc);
    return *this;
}

auto SrbPdfDocument::operator==(SrbPdfDocument& doc) const -> bool { return this->doc->equals(doc.doc); }

void SrbPdfDocument::assign(SrbPdfDocumentInterface* doc) { this->doc->assign(doc); }

auto SrbPdfDocument::equals(SrbPdfDocumentInterface* doc) const -> bool { return this->doc->equals(doc); }

auto SrbPdfDocument::save(fs::path const& file, GError** error) const -> bool { return doc->save(file, error); }

auto SrbPdfDocument::load(fs::path const& file, std::string password, GError** error) -> bool {
    return doc->load(file, password, error);
}

auto SrbPdfDocument::load(std::unique_ptr<std::string> data, std::string password, GError** error) -> bool {
    return doc->load(std::move(data), password, error);
}

auto SrbPdfDocument::isLoaded() const -> bool { return doc->isLoaded(); }

void SrbPdfDocument::reset() { doc->reset(); }

auto SrbPdfDocument::getPage(size_t page) const -> SrbPdfPageSPtr { return doc->getPage(page); }

auto SrbPdfDocument::getPageCount() const -> size_t { return doc->getPageCount(); }

auto SrbPdfDocument::getContentsIter() const -> SrbPdfBookmarkIterator* { return doc->getContentsIter(); }
