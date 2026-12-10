#include "Font.h"

#include <cstdlib>  // for atof
#include <regex>    // for match_results, rege...
#include <sstream>  // for basic_ostream, oper...
#include <utility>  // for move

#include "util/serdesstream.h"
#include "util/serializing/ObjectInputStream.h"   // for ObjectInputStream
#include "util/serializing/ObjectOutputStream.h"  // for ObjectOutputStream

SrbFont::SrbFont(std::string name, double size) {
    setName(std::move(name));
    setSize(size);
}

auto SrbFont::getName() const -> const std::string& { return this->name; }

void SrbFont::setName(std::string name) { this->name = std::move(name); }

auto SrbFont::getSize() const -> double { return size; }

void SrbFont::setSize(double size) { this->size = size; }

SrbFont::SrbFont(const char* description) {
    // See https://stackoverflow.com/questions/44949784/c-regex-which-group-matched for
    // a good overview of regular expressions in C++.
    std::regex pangoFontDescriptionRegex{"^(.*) (\\d+[.]?\\d*)$"};

    std::match_results<const char*> results;
    std::regex_search(description, results, pangoFontDescriptionRegex);

    if (results.size() > 1) {
        this->name = results[1].str();
    } else {
        this->name = "";
    }

    if (results.size() > 2) {
        this->size = atof(results[2].str().c_str());
    } else {
        this->size = 0;
    }
}

SrbFont& SrbFont::operator=(const std::string& description) { return *this = SrbFont(description.c_str()); }

auto SrbFont::asString() const -> std::string {
    auto result = serdes_stream<std::stringstream>();
    result << getName() << " " << getSize();

    return result.str();
}

void SrbFont::serialize(ObjectOutputStream& out) const {
    out.writeObject("XojFont");

    out.writeString(this->name);
    out.writeDouble(this->size);

    out.endObject();
}

void SrbFont::readSerialized(ObjectInputStream& in) {
    in.readObject("XojFont");

    this->name = in.readString();
    this->size = in.readDouble();

    in.endObject();
}
