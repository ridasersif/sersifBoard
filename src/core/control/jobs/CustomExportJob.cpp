#include "CustomExportJob.h"

#include <memory>   // for unique_ptr
#include <utility>  // for move

#include "control/Control.h"                   // for Control
#include "control/jobs/BaseExportJob.h"        // for BaseExportJob::ExportType
#include "control/jobs/ExportParameters.h"     // for ExportParameters
#include "model/Document.h"                    // for Document
#include "pdf/base/SrbPdfExport.h"             // for SrbPdfExport
#include "pdf/base/SrbPdfExportFactory.h"      // for SrbPdfExportFactory
#include "util/SrbMsgBox.h"                    // for SrbMsgBox
#include "util/i18n.h"                         // for _, FS, _F

#include "ImageExport.h"  // for ImageExport, EXPORT_GR...


CustomExportJob::CustomExportJob(Control* control, fs::path output, std::unique_ptr<ExportParameters> params):
        BaseExportJob(control, _("Custom Export")), parameters(std::move(params)) {
    this->filepath = std::move(output);
}

CustomExportJob::~CustomExportJob() = default;

/**
 * Create one Graphics file per page
 */
void CustomExportJob::exportGraphics() {
    ImageExport imgExport(control->getDocument(), filepath, parameters->format, parameters->backgroundType,
                          parameters->pageRanges);
    if (parameters->format == EXPORT_GRAPHICS_PNG) {
        imgExport.setQualityParameter(parameters->qualityParameter);
    }
    imgExport.exportGraphics(control);
    errorMsg = imgExport.getLastErrorMsg();
}

void CustomExportJob::run() {
    if (parameters->format == EXPORT_GRAPHICS_PDF) {
        // don't lock the page here for the whole flow, else we get a dead lock...
        // the ui is blocked, so there should be no changes...
        Document* doc = control->getDocument();

        std::unique_ptr<SrbPdfExport> pdfe =
                SrbPdfExportFactory::createExport(doc, control, parameters->pdfExportBackend);

        pdfe->setExportBackground(parameters->backgroundType);

        if (!pdfe->createPdf(this->filepath, parameters->pageRanges, parameters->progressiveMode)) {
            this->errorMsg = pdfe->getLastError();
        }

    } else {
        exportGraphics();
    }
}

void CustomExportJob::afterRun() {
    if (!this->lastError.empty()) {
        SrbMsgBox::showErrorToUser(control->getGtkWindow(), this->lastError);
    }
}
