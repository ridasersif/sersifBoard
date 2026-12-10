#include "SrbExportHandler.h"

#include <memory>  // for unique_ptr, __shared_p...
#include <string>  // for string, allocator, ope...

#include "control/pagetype/PageTypeHandler.h"  // for PageTypeHandler
#include "control/xml/XmlImageNode.h"          // for XmlImageNode
#include "control/xml/XmlNode.h"               // for XmlNode
#include "control/xml/XmlTextNode.h"           // for XmlTextNode
#include "control/srbfile/XmlAttrs.h"          // for xml_attrs
#include "control/srbfile/XmlTags.h"           // for xml_tags
#include "model/Image.h"                       // for Image
#include "model/PageType.h"                    // for PageTypeFormat, PageType
#include "model/SrbPage.h"                     // for SrbPage

#include "config.h"  // for PROJECT_STRING, PROJEC...

class AudioContent;
class Stroke;
class XmlAudioNode;
class XmlPointNode;

SrbExportHandler::SrbExportHandler() = default;

SrbExportHandler::~SrbExportHandler() = default;

void SrbExportHandler::visitImage(XmlImageNode* image, const Image* i) { image->setImage(i->getImage()); }

/**
 * Export the fill attributes
 */
void SrbExportHandler::visitStrokeExtended(XmlPointNode* stroke, const Stroke* s) {
    // Fill is not exported in .xoj
    // Line style is also not supported
}

auto SrbExportHandler::getRootTag(const fs::path& target) const -> srb::xml_tags::Type {
    return srb::xml_tags::Type::XOURNAL;
}

void SrbExportHandler::writeHeader() {
    this->root->setAttrib(srb::xml_attrs::CREATOR_STR, PROJECT_STRING);
    // Keep this version on 2, as this is anyway not read by Xournal
    this->root->setAttrib(srb::xml_attrs::FILEVERSION_STR, "2");
    this->root->addChild(
            new XmlTextNode(srb::xml_tags::NAMES[srb::xml_tags::Type::TITLE],
                            std::string{"Xournal document (Compatibility) - see "} + PROJECT_HOMEPAGE_URL));
}

void SrbExportHandler::writeSolidBackground(XmlNode* background, ConstPageRef p) {
    using srb::xml_attrs::BackgroundType;
    background->setAttrib(srb::xml_attrs::TYPE_STR, BackgroundType::NAMES[BackgroundType::SOLID]);
    background->setAttrib(srb::xml_attrs::COLOR_STR, getColorStr(p->getBackgroundColor()));

    PageTypeFormat bgFormat = p->getBackgroundType().format;
    std::string format;

    format = PageTypeHandler::getStringForPageTypeFormat(bgFormat);
    if (bgFormat != PageTypeFormat::Plain && bgFormat != PageTypeFormat::Ruled && bgFormat != PageTypeFormat::Lined &&
        bgFormat != PageTypeFormat::Graph) {
        format = "plain";
    }

    background->setAttrib(srb::xml_attrs::STYLE_STR, format);
}

void SrbExportHandler::writeAudio(XmlNode* node, const AudioContent& audio) {
    // Do nothing since audio is not supported by Xournal
}

void SrbExportHandler::writeBackgroundName(XmlNode* background, ConstPageRef p) {
    // Do nothing since background name is not supported by Xournal
}
