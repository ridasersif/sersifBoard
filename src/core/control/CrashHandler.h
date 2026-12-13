/*
 * Sersif Board
 *
 * Error handler, prints a stacktrace if Sersif Board crashes
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

class Document;
void setEmergencyDocument(const Document* doc);
void installCrashHandlers();
void emergencySave();
