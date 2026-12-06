/*
 * Sersif Board
 *
 * Error handler, prints a stacktrace if Sersif Board crashes
 *
 * @author Original open-source contributors (see AUTHORS)
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

class Document;
void setEmergencyDocument(const Document* doc);
void installCrashHandlers();
void emergencySave();
