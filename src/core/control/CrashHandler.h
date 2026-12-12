/*
 * Sersif Board
 *
 * Error handler, prints a stacktrace if Sersif Board crashes
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

class Document;
void setEmergencyDocument(const Document* doc);
void installCrashHandlers();
void emergencySave();
