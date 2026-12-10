#include "PopplerGlibDocument.h"

#include <memory>    // for make_shared, unique_ptr
#include <optional>  // for optional
#include <utility>   // for move

#include <poppler-document.h>  // for poppler_document_get_n_...

#include "util/PathUtil.h"  // for toUri

#include "PopplerGlibPage.h"                  // for PopplerGlibPage
#include "PopplerGlibPageBookmarkIterator.h"  // for PopplerGlibPageBookmark...
#include "filesystem.h"                       // for path

class SrbPdfBookmarkIterator;

using std::string;

namespace {

struct SharedBytesHolder {
    std::shared_ptr<const std::string> buffer;
};

PopplerDocument* openPopplerFromSharedBytes(const std::shared_ptr<const std::string>& data, const std::string& password,
                                            GError** error) {
    if (!data) {
        return nullptr;
    }
    auto* holder = new SharedBytesHolder{data};
    GBytes* bytes = g_bytes_new_with_free_func(
            data->data(), data->size(), [](gpointer d) { delete static_cast<SharedBytesHolder*>(d); }, holder);
    PopplerDocument* doc = poppler_document_new_from_bytes(bytes, password.c_str(), error);
    g_bytes_unref(bytes);
    return doc;
}

}  // namespace

PopplerGlibDocument::PopplerGlibDocument(): mutex(std::make_shared<std::mutex>()) {}

PopplerGlibDocument::PopplerGlibDocument(const PopplerGlibDocument& doc):
        document(doc.document),
        mutex(doc.mutex ? doc.mutex : std::make_shared<std::mutex>()),
        sourcePath(doc.sourcePath),
        sourceBytes(doc.sourceBytes),
        sourcePassword(doc.sourcePassword) {
    if (document) {
        g_object_ref(document);
    }
}

PopplerGlibDocument::~PopplerGlibDocument() {
    if (document) {
        g_object_unref(document);
        document = nullptr;
    }
}

void PopplerGlibDocument::assign(SrbPdfDocumentInterface* doc) {
    if (this == doc) {
        return;
    }

    auto* popplerdoc = dynamic_cast<PopplerGlibDocument*>(doc);
    if (!popplerdoc) {
        reset();
        return;
    }

    if (popplerdoc->document) {
        g_object_ref(popplerdoc->document);
    }
    if (document) {
        g_object_unref(document);
    }

    document = popplerdoc->document;
    mutex = popplerdoc->mutex ? popplerdoc->mutex : std::make_shared<std::mutex>();
    sourcePath = popplerdoc->sourcePath;
    sourceBytes = popplerdoc->sourceBytes;
    sourcePassword = popplerdoc->sourcePassword;
}

auto PopplerGlibDocument::equals(SrbPdfDocumentInterface* doc) const -> bool {
    auto* popplerdoc = dynamic_cast<PopplerGlibDocument*>(doc);
    return popplerdoc != nullptr && document == popplerdoc->document;
}

auto PopplerGlibDocument::save(fs::path const& file, GError** error) const -> bool {
    if (document == nullptr) {
        return false;
    }

    auto uri = Util::toUri(file);
    if (!uri) {
        return false;
    }
    return poppler_document_save(document, uri->c_str(), error);
}

auto PopplerGlibDocument::load(fs::path const& file, string password, GError** error) -> bool {
    auto uri = Util::toUri(file);
    if (!uri) {
        return false;
    }

    if (document) {
        g_object_unref(document);
        document = nullptr;
    }

    this->document = poppler_document_new_from_file(uri->c_str(), password.c_str(), error);
    if (this->document != nullptr) {
        this->sourcePath = file;
        this->sourceBytes.reset();
        this->sourcePassword = std::move(password);
        return true;
    }

    this->sourcePath.clear();
    this->sourceBytes.reset();
    this->sourcePassword.clear();
    return false;
}

auto PopplerGlibDocument::load(std::unique_ptr<std::string> data, string password, GError** error) -> bool {
    if (document) {
        g_object_unref(document);
        document = nullptr;
    }

    if (!data) {
        this->sourcePath.clear();
        this->sourceBytes.reset();
        this->sourcePassword.clear();
        return false;
    }

    std::shared_ptr<const std::string> sharedData(std::move(data));
    this->document = openPopplerFromSharedBytes(sharedData, password, error);
    if (this->document != nullptr) {
        this->sourcePath.clear();
        this->sourceBytes = std::move(sharedData);
        this->sourcePassword = std::move(password);
        return true;
    }

    this->sourcePath.clear();
    this->sourceBytes.reset();
    this->sourcePassword.clear();
    return false;
}

auto PopplerGlibDocument::isLoaded() const -> bool { return this->document != nullptr; }

void PopplerGlibDocument::reset() {
    if (document) {
        g_object_unref(document);
        document = nullptr;
    }
    sourcePath.clear();
    sourceBytes.reset();
    sourcePassword.clear();
}

auto PopplerGlibDocument::getPage(size_t page) const -> SrbPdfPageSPtr {
    if (document == nullptr) {
        return nullptr;
    }

    PopplerPage* pg = poppler_document_get_page(document, int(page));
    if (pg == nullptr) {
        return nullptr;
    }
    SrbPdfPageSPtr pageptr = std::make_shared<PopplerGlibPage>(pg, document, mutex);
    g_object_unref(pg);

    return pageptr;
}

auto PopplerGlibDocument::getPageCount() const -> size_t {
    if (document == nullptr) {
        return 0;
    }

    return size_t(poppler_document_get_n_pages(document));
}

auto PopplerGlibDocument::getContentsIter() const -> SrbPdfBookmarkIterator* {
    if (document == nullptr) {
        return nullptr;
    }

    PopplerIndexIter* iter = poppler_index_iter_new(document);

    if (iter == nullptr) {
        return nullptr;
    }

    return new PopplerGlibPageBookmarkIterator(iter, document);
}

auto PopplerGlibDocument::cloneForWorker() const -> std::unique_ptr<SrbPdfDocumentInterface> {
    auto cloned = std::make_unique<PopplerGlibDocument>();
    if (this->document == nullptr) {
        return cloned;
    }

    if (this->sourceBytes) {
        PopplerDocument* newDoc = openPopplerFromSharedBytes(this->sourceBytes, this->sourcePassword, nullptr);
        if (newDoc != nullptr) {
            cloned->document = newDoc;
            cloned->sourceBytes = this->sourceBytes;
            cloned->sourcePassword = this->sourcePassword;
        }
        return cloned;
    }

    if (!this->sourcePath.empty()) {
        if (auto uri = Util::toUri(this->sourcePath)) {
            PopplerDocument* newDoc =
                    poppler_document_new_from_file(uri->c_str(), this->sourcePassword.c_str(), nullptr);
            if (newDoc != nullptr) {
                cloned->document = newDoc;
                cloned->sourcePath = this->sourcePath;
                cloned->sourcePassword = this->sourcePassword;
            }
        }
    }

    return cloned;
}
