/*
 * Sersif Board
 *
 * Export a document for as .xoj compatible for Xournal,
 * remove all additional features which break the compatibility
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include "model/PageRef.h"  // for PageRef

#include "SaveHandler.h"  // for SaveHandler

class AudioContent;
class Image;
class Stroke;
class XmlImageNode;
class XmlNode;
class XmlPointNode;


class SrbExportHandler: public SaveHandler {
public:
    SrbExportHandler();
    ~SrbExportHandler() override;

protected:
    void visitImage(XmlImageNode* image, const Image* i) override;

    /**
     * Export the fill attributes
     */
    void visitStrokeExtended(XmlPointNode* stroke, const Stroke* s) override;
    srb::xml_tags::Type getRootTag(const fs::path& target) const override;
    void writeHeader() override;
    void writeSolidBackground(XmlNode* background, ConstPageRef p) override;
    void writeAudio(XmlNode* node, const AudioContent& audio) override;
    void writeBackgroundName(XmlNode* background, ConstPageRef p) override;

private:
};
