/*
 * Sersif Board
 *
 * Wrapper for undo / redo stuff, to move out the logic of the main Control class
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <vector>  // for vector

class Control;
class Layer;
class Element;

class UndoRedoController {
private:
    UndoRedoController(Control* control);
    virtual ~UndoRedoController();

private:
    void before();
    void after();

public:
    static void undo(Control* control);
    static void redo(Control* control);

private:
    /**
     * Controller
     */
    Control* control = nullptr;

    /**
     * Layer of the selection before change
     */
    Layer* layer = nullptr;

    /**
     * Selected elements
     */
    std::vector<const Element*> elements;
};
