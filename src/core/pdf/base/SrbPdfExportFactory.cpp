#include "SrbPdfExportFactory.h"

#include "model/Document.h"

#include "QPdfExport.h"
#include "SrbCairoPdfExport.h"  // for SrbCairoPdfExport

class SrbPdfExport;

SrbPdfExportFactory::SrbPdfExportFactory() = default;

SrbPdfExportFactory::~SrbPdfExportFactory() = default;

auto SrbPdfExportFactory::createExport(const Document* doc, ProgressListener* listener, PdfExportBackend backend)
        -> std::unique_ptr<SrbPdfExport> {
    if (!doc->getPdfFilepath().empty()) {
        switch (backend) {
            case PdfExportBackend::DEFAULT:  // fallback to qpdf/podofo/mupdf/cairo in that order
#ifdef ENABLE_QPDF
            case PdfExportBackend::QPDF:
                return std::make_unique<QPdfExport>(doc, listener);
#endif
            case PdfExportBackend::CAIRO:
            default:  // The requested backend has not been included in this build
                return std::make_unique<SrbCairoPdfExport>(doc, listener);
        }
    }
    return std::make_unique<SrbCairoPdfExport>(doc, listener);
}
