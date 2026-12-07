-- =====================================================================
-- Sersif Académie — Studio Mécanique & Tableaux (CRMEF 2026 Tawsif)
-- * Tableaux Blanc / Noir / Vert pleine page A4 (Portrait & Paysage)
-- * Typographie mathématique Cambria Bold Italic + Indices & Flèches Vecteurs
-- * Détection sombre/clair exacte par page + 21 outils Mécanique Tawsif
-- =====================================================================

local function resolveBoardDir()
  local info = debug.getinfo(1, "S")
  if info and info.source and info.source:sub(1, 1) == "@" then
    local scriptPath = info.source:sub(2)
    local sep = package.config:sub(1, 1)
    local dir = scriptPath:match("^(.*)[/\\]")
    if dir and #dir > 0 then
      local candidate = dir .. sep .. "boards" .. sep
      local probe = io.open(candidate .. "board-black-l.png", "rb")
      if probe then
        probe:close()
        return candidate
      end
    end
  end
  local localApp = os.getenv("LOCALAPPDATA")
  if localApp and #localApp > 0 then
    return localApp .. "\\xournalpp\\plugins\\SersifPhysiqueStudio\\boards\\"
  end
  return "plugins/SersifPhysiqueStudio/boards/"
end

local BOARD_DIR = resolveBoardDir()

function initUi()
  -- 0. Menus Barre Supérieure : Tableaux + 4 En-têtes + 4 Watermarks (Page / Toutes)
  app.registerUi({
    menu = "Studio: Choisir Tableau (Blanc / Quadrillé / Noir / Vert)",
    callback = "openBoardMenu",
    toolbarId = "SERSIF_BOARD_MENU",
    iconName = "sersif-menu-board",
  })
  app.registerUi({
    menu = "Studio: Choisir En-tête Sersif Académie (4 modèles)",
    callback = "openHeaderMenu",
    toolbarId = "SERSIF_HEADER_MENU",
    iconName = "sersif-menu-header",
  })
  app.registerUi({
    menu = "Studio: Choisir Watermark Sersif Académie (4 modèles)",
    callback = "openWmMenu",
    toolbarId = "SERSIF_WM_MENU",
    iconName = "sersif-menu-wm",
  })

  -- 1. Systèmes de Coordonnées & Cinématique du Point (Tawsif §1-2)
  app.registerUi({
    menu = "Mécanique: Repère Cartésien 2D (O, i, j)",
    callback = "insertMec2D",
    toolbarId = "SERSIF_MEC_2D",
    iconName = "sersif-mec-2d",
    accelerator = "<Control><Alt>1",
  })
  app.registerUi({
    menu = "Mécanique: Repère Cartésien 3D (O, x, y, z)",
    callback = "insertMec3D",
    toolbarId = "SERSIF_MEC_3D",
    iconName = "sersif-mec-3d",
    accelerator = "<Control><Alt>2",
  })
  app.registerUi({
    menu = "Mécanique: Base Polaire (r, θ, er, eθ)",
    callback = "insertMecPolaire",
    toolbarId = "SERSIF_MEC_POLAIRE",
    iconName = "sersif-mec-polaire",
  })
  app.registerUi({
    menu = "Mécanique: Coordonnées Cylindriques (r, θ, z)",
    callback = "insertMecCylindrique",
    toolbarId = "SERSIF_MEC_CYL",
    iconName = "sersif-mec-cyl",
    accelerator = "<Control><Alt>y",
  })
  app.registerUi({
    menu = "Mécanique: Coordonnées Sphériques (r, θ, φ)",
    callback = "insertMecSpherique",
    toolbarId = "SERSIF_MEC_SPH",
    iconName = "sersif-mec-sph",
    accelerator = "<Control><Alt>s",
  })
  app.registerUi({
    menu = "Mécanique: Base de Frenet (M, T, N, a)",
    callback = "insertMecFrenet",
    toolbarId = "SERSIF_MEC_FRENET",
    iconName = "sersif-mec-frenet",
  })

  -- 2. Dynamique du Point, Énergie, Kepler, Chocs (Tawsif §3-6, §10-12)
  app.registerUi({
    menu = "Mécanique: Champ de Pesanteur & Tir Balistique",
    callback = "insertMecBalistique",
    toolbarId = "SERSIF_MEC_BALISTIQUE",
    iconName = "sersif-mec-balistique",
  })
  app.registerUi({
    menu = "Mécanique: Puits d'Énergie Potentielle Ep(x)",
    callback = "insertMecPotentiel",
    toolbarId = "SERSIF_MEC_POTENTIEL",
    iconName = "sersif-mec-potentiel",
  })
  app.registerUi({
    menu = "Mécanique: Forces Centrales & Orbite de Kepler",
    callback = "insertMecKepler",
    toolbarId = "SERSIF_MEC_KEPLER",
    iconName = "sersif-mec-kepler",
    accelerator = "<Control><Alt>k",
  })
  app.registerUi({
    menu = "Mécanique: Chocs Élastiques / Inélastiques",
    callback = "insertMecChoc",
    toolbarId = "SERSIF_MEC_CHOC",
    iconName = "sersif-mec-choc",
  })

  -- 3. Oscillateurs Harmoniques, Amortissement & Résonance (Tawsif §7-9)
  app.registerUi({
    menu = "Oscillateur: Ressort + Masse (Régime Libre)",
    callback = "insertMecRessort",
    toolbarId = "SERSIF_MEC_RESSORT",
    iconName = "sersif-mec-ressort",
    accelerator = "<Control><Alt>r",
  })
  app.registerUi({
    menu = "Oscillateur: Régimes Amortis (Pseudopériodique, Critique)",
    callback = "insertMecAmorti",
    toolbarId = "SERSIF_MEC_AMORTI",
    iconName = "sersif-mec-amorti",
  })
  app.registerUi({
    menu = "Oscillateur: Courbe de Résonance Xm(ω)",
    callback = "insertMecResonance",
    toolbarId = "SERSIF_MEC_RESONANCE",
    iconName = "sersif-mec-resonance",
  })

  -- 4. Mécanique du Solide, Coulomb, Euler, Coriolis, Pendules, Poulie
  app.registerUi({
    menu = "Solide: Plan Incliné + Cône de Frottement (Coulomb)",
    callback = "insertMecPlanCoulomb",
    toolbarId = "SERSIF_MEC_PLAN_COULOMB",
    iconName = "sersif-mec-plan-coulomb",
    accelerator = "<Control><Alt>3",
  })
  app.registerUi({
    menu = "Solide: Rotation Axe Fixe (Δ, ω) & Inertie",
    callback = "insertMecRotationAxe",
    toolbarId = "SERSIF_MEC_ROTATION_AXE",
    iconName = "sersif-mec-rotation-axe",
  })
  app.registerUi({
    menu = "Solide: Référentiel Barycentrique R* (Koenig)",
    callback = "insertMecSolideRef",
    toolbarId = "SERSIF_MEC_SOLIDE_REF",
    iconName = "sersif-mec-solide-ref",
  })
  app.registerUi({
    menu = "Solide: Angles d'Euler (ψ, θ, φ)",
    callback = "insertMecEuler",
    toolbarId = "SERSIF_MEC_EULER",
    iconName = "sersif-mec-euler",
    accelerator = "<Control><Alt>e",
  })
  app.registerUi({
    menu = "Réf. Non Galiléen: Force de Coriolis & Entraînement",
    callback = "insertMecCoriolis",
    toolbarId = "SERSIF_MEC_CORIOLIS",
    iconName = "sersif-mec-coriolis",
  })
  app.registerUi({
    menu = "Pendule: Pendule Simple (l, m, θ)",
    callback = "insertMecPenduleSimple",
    toolbarId = "SERSIF_MEC_PENDULE_SIMPLE",
    iconName = "sersif-mec-pendule-simple",
    accelerator = "<Control><Alt>p",
  })
  app.registerUi({
    menu = "Pendule: Pendule Pesant / Composé (O, G, Δ)",
    callback = "insertMecPendulePesant",
    toolbarId = "SERSIF_MEC_PENDULE_PESANT",
    iconName = "sersif-mec-pendule-pesant",
  })
  app.registerUi({
    menu = "Solide: Poulie & Masses (Machine d'Atwood / J)",
    callback = "insertMecPoulie",
    toolbarId = "SERSIF_MEC_POULIE",
    iconName = "sersif-mec-poulie",
  })

  -- 5. Lignes Scientifiques Mécaniques
  app.registerUi({
    menu = "Ligne: Axe de Symétrie / Rotation (Long - Point)",
    callback = "setLineAxis",
    toolbarId = "SERSIF_LINE_AXIS",
    iconName = "sersif-line-axis",
  })
  app.registerUi({
    menu = "Ligne: Pointillés Fins de Projection",
    callback = "setLineProj",
    toolbarId = "SERSIF_LINE_PROJ",
    iconName = "sersif-line-proj",
  })
end

-- ---------------------------------------------------------------------
-- Détection exacte par page (Jamais d'encre blanche sur page blanche!)
-- ---------------------------------------------------------------------

local function detectBoardDark()
  local ok, doc = pcall(app.getDocumentStructure)
  if ok and doc and doc.pages and doc.currentPage and doc.pages[doc.currentPage] then
    local p = doc.pages[doc.currentPage]
    if p.backgroundColor and p.backgroundColor < 0x808080 then
      return true
    end
    local savedLayer = p.currentLayer or 1
    local pw, ph = p.pageWidth or 595.28, p.pageHeight or 841.89
    if p.layers and #p.layers >= 2 and (not p.backgroundColor or p.backgroundColor == 0xffffff) then
      app.setCurrentLayer(1)
      local okImg, imgs = pcall(app.getImages, "layer")
      app.setCurrentLayer(savedLayer)
      if okImg and imgs and #imgs > 0 then
        for _, img in ipairs(imgs) do
          if img.width and img.height and img.width > pw * 0.72 and img.height > ph * 0.72 then
            return true
          end
        end
      end
    end
  end
  return false
end

local function getThemeColors()
  if detectBoardDark() then
    return {
      ink    = 0xf8fafc,
      blue   = 0x38bdf8,
      green  = 0x4ade80,
      red    = 0xf87171,
      amber  = 0xfacc15,
      purple = 0xc084fc,
      muted  = 0x94a3b8,
    }
  else
    return {
      ink    = 0x0f172a,
      blue   = 0x1d4ed8,
      green  = 0x15803d,
      red    = 0xdc2626,
      amber  = 0xb45309,
      purple = 0x7e22ce,
      muted  = 0x64748b,
    }
  end
end

local function getPageInfo()
  local ok, doc = pcall(app.getDocumentStructure)
  if ok and doc and doc.pages and doc.currentPage and doc.pages[doc.currentPage] then
    local p = doc.pages[doc.currentPage]
    return p.pageWidth or 595.28, p.pageHeight or 841.89, p.layers and #p.layers or 1, p.currentLayer or 1
  end
  return 595.28, 841.89, 1, 1
end

local function getCenter()
  local pw, ph = getPageInfo()
  return pw * 0.5, ph * 0.44
end

-- ---------------------------------------------------------------------
-- 0. Gestion des Calques (Fond / En-tête / Watermark) + Menus Barre Haute
-- ---------------------------------------------------------------------

local function ensureDualLayers()
  local _, _, numLayers = getPageInfo()
  if numLayers < 2 then
    app.activateAction("layer-new-below-current")
    app.setCurrentLayer(1)
    app.setCurrentLayerName("Tableau (Fond)")
    app.setCurrentLayer(2)
    app.setCurrentLayerName("Cours (Écriture)")
  end
end

local function classifyLayer1Image(img, pw, ph)
  local w = img.width or 0
  local h = img.height or 0
  local y = img.y or 0
  if w > pw * 0.72 and h > ph * 0.72 then
    return "board"
  elseif y < ph * 0.14 and h < ph * 0.16 then
    return "header"
  else
    return "wm"
  end
end

local function removeLayer1ByKind(kind, pw, ph)
  app.setCurrentLayer(1)
  local okImg, imgs = pcall(app.getImages, "layer")
  if okImg and imgs and #imgs > 0 then
    local toDelete = {}
    for _, img in ipairs(imgs) do
      if img.ref and classifyLayer1Image(img, pw, ph) == kind then
        table.insert(toDelete, img.ref)
      end
    end
    if #toDelete > 0 then
      app.clearSelection()
      app.addToSelection(toDelete)
      app.activateAction("delete")
    end
  end
end

local function runAcrossPages(allPages, fn)
  if not allPages then
    fn()
    return
  end
  local ok, doc = pcall(app.getDocumentStructure)
  if not ok or not doc or not doc.pages then
    fn()
    return
  end
  local origPage = doc.currentPage or 1
  local total = #doc.pages
  for i = 1, total do
    app.setCurrentPage(i)
    fn()
  end
  app.setCurrentPage(origPage)
  app.setCurrentLayer(2)
  app.refreshPage()
end

local function applyBoardModeCurrent(mode)
  local pw, ph = getPageInfo()
  ensureDualLayers()
  removeLayer1ByKind("board", pw, ph)

  if mode == "white_lined" or mode == "white_graph" then
    app.changeCurrentPageBackground(mode == "white_graph" and "graph" or "lined")
    app.setCurrentLayer(2)
    app.changeToolColor({ color = 0x000000, tool = "pen" })
    app.changeToolColor({ color = 0x000000, tool = "text" })
  else
    app.changeCurrentPageBackground("plain")
    local orient = (pw > ph) and "l" or "p"
    local fileMap = {
      papier_froisse = "board-papier-froisse-" .. orient .. ".png",
      ardoise        = "board-ardoise-" .. orient .. ".png",
      graphite       = "board-graphite-" .. orient .. ".png",
      bleu           = "board-bleu-" .. orient .. ".png",
      vert           = "board-vert-craie-" .. orient .. ".png",
      green          = "board-green-" .. orient .. ".png",
      black          = "board-black-" .. orient .. ".png",
    }
    if mode == "papier_froisse" then
      app.changeCurrentPageBackground("plain")
    end
    local file = BOARD_DIR .. (fileMap[mode] or ("board-black-" .. orient .. ".png"))
    app.addImages({
      images = {
        {
          path = file,
          x = 0,
          y = 0,
          maxWidth = math.ceil(pw),
          maxHeight = math.ceil(ph),
          aspectRatio = false,
        },
      },
      allowUndoRedoAction = "none",
    })
    app.setCurrentLayer(2)
    if mode == "papier_froisse" then
      app.changeToolColor({ color = 0x0f172a, tool = "pen" })
      app.changeToolColor({ color = 0x0f172a, tool = "text" })
    elseif mode == "ardoise" or mode == "graphite" or mode == "bleu" or mode == "vert" then
      app.changeToolColor({ color = 0xffffff, tool = "pen" })
      app.changeToolColor({ color = 0xffffff, tool = "text" })
    else
      app.changeToolColor({ color = 0xf8fafc, tool = "pen" })
      app.changeToolColor({ color = 0xf8fafc, tool = "text" })
    end
  end

  app.changeActionState("tool-pen-fill", false)
  app.refreshPage()
end

local function applyHeaderStyleCurrent(styleId)
  local pw, ph = getPageInfo()
  ensureDualLayers()
  removeLayer1ByKind("header", pw, ph)
  if styleId == 0 then
    app.setCurrentLayer(2)
    app.refreshPage()
    return
  end

  local dark = detectBoardDark()
  local suffix = dark and "-dark.png" or "-light.png"
  local file = BOARD_DIR .. "header-" .. tostring(styleId) .. suffix
  app.setCurrentLayer(1)
  app.addImages({
    images = {
      {
        path = file,
        x = 12,
        y = 6,
        maxWidth = math.floor(pw - 24),
        maxHeight = 52,
        aspectRatio = true,
      },
    },
    allowUndoRedoAction = "none",
  })
  app.setCurrentLayer(2)
  app.refreshPage()
end

local function applyWatermarkStyleCurrent(styleId)
  local pw, ph = getPageInfo()
  ensureDualLayers()
  removeLayer1ByKind("wm", pw, ph)
  if styleId == 0 then
    app.setCurrentLayer(2)
    app.refreshPage()
    return
  end

  local dark = detectBoardDark()
  local suffix = dark and "-dark.png" or "-light.png"
  local file = BOARD_DIR .. "wm-" .. tostring(styleId) .. suffix
  local spec
  if styleId == 1 then
    local w, h = math.floor(pw * 0.68), math.floor(ph * 0.48)
    spec = { path = file, x = math.floor((pw - w) * 0.5), y = math.floor((ph - h) * 0.52), maxWidth = w, maxHeight = h, aspectRatio = true }
  elseif styleId == 2 then
    local w, h = math.floor(pw * 0.88), math.floor(ph * 0.64)
    spec = { path = file, x = math.floor((pw - w) * 0.5), y = math.floor(ph * 0.18), maxWidth = w, maxHeight = h, aspectRatio = true }
  elseif styleId == 3 then
    local w, h = 34, math.floor(ph * 0.66)
    spec = { path = file, x = math.floor(pw - 42), y = math.floor(ph * 0.18), maxWidth = w, maxHeight = h, aspectRatio = true }
  else
    local s = 135
    spec = { path = file, x = math.floor(pw - 155), y = math.floor(ph - 150), maxWidth = s, maxHeight = s, aspectRatio = true }
  end

  app.setCurrentLayer(1)
  app.addImages({ images = { spec }, allowUndoRedoAction = "none" })
  app.setCurrentLayer(2)
  app.refreshPage()
end

-- État mémorisé pour application immédiate + bouton "Toutes les pages"
local lastBoardMode = "black"
local lastHeaderStyle = 1
local lastWmStyle = 1

function openBoardMenu()
  app.openDialog(
    "Choisis le Tableau (clic = applique immédiatement sur la page actuelle) :",
    { "Blanc Ligné", "Blanc Quadrillé", "Papier Froissé (Texture)", "Tableau Noir", "Tableau Ardoise (Craie)",
      "Tableau Graphite (Poussière)", "Tableau Bleu Nuit (Craie)", "Tableau Vert (Craie)",
      "Appliquer → Toutes Pages", "Fermer" },
    "onBoardPick"
  )
end

function onBoardPick(choice)
  local map = {
    [1] = "white_lined",
    [2] = "white_graph",
    [3] = "papier_froisse",
    [4] = "black",
    [5] = "ardoise",
    [6] = "graphite",
    [7] = "bleu",
    [8] = "vert",
  }
  if map[choice] then
    lastBoardMode = map[choice]
    runAcrossPages(false, function() applyBoardModeCurrent(lastBoardMode) end)
  elseif choice == 9 then
    runAcrossPages(true, function() applyBoardModeCurrent(lastBoardMode) end)
  end
end

function openHeaderMenu()
  app.openDialog(
    "Choisis un style d'En-tête (Logo + WhatsApp + FB + YouTube + Site) :",
    { "1: Pills Pro", "2: Minimaliste", "3: Vert/Or", "4: Badge Coin", "→ Toutes Pages", "Supprimer Tout", "Fermer" },
    "onHeaderPick"
  )
end

function onHeaderPick(choice)
  if choice >= 1 and choice <= 4 then
    lastHeaderStyle = choice
    runAcrossPages(false, function() applyHeaderStyleCurrent(lastHeaderStyle) end)
  elseif choice == 5 then
    runAcrossPages(true, function() applyHeaderStyleCurrent(lastHeaderStyle) end)
  elseif choice == 6 then
    runAcrossPages(true, function() applyHeaderStyleCurrent(0) end)
  end
end

function openWmMenu()
  app.openDialog(
    "Choisis un style de Watermark (clic = applique sur la page actuelle) :",
    { "1: Centre 26°", "2: Mosaïque", "3: Marge Droite", "4: Sceau Officiel", "→ Toutes Pages", "Supprimer Tout", "Fermer" },
    "onWmPick"
  )
end

function onWmPick(choice)
  if choice >= 1 and choice <= 4 then
    lastWmStyle = choice
    runAcrossPages(false, function() applyWatermarkStyleCurrent(lastWmStyle) end)
  elseif choice == 5 then
    runAcrossPages(true, function() applyWatermarkStyleCurrent(lastWmStyle) end)
  elseif choice == 6 then
    runAcrossPages(true, function() applyWatermarkStyleCurrent(0) end)
  end
end

-- ---------------------------------------------------------------------
-- Primitives Géométriques + Typographie Cambria Mathématique
-- ---------------------------------------------------------------------

local function addPoly(strokes, pts, color, width, lineStyle, fillAlpha)
  local xs, ys = {}, {}
  for i = 1, #pts, 2 do
    table.insert(xs, pts[i])
    table.insert(ys, pts[i + 1])
  end
  table.insert(strokes, {
    x = xs,
    y = ys,
    tool = "pen",
    color = color,
    width = width or 1.6,
    fill = fillAlpha or -1,
    lineStyle = lineStyle or "plain",
  })
end

local function makeLine(x1, y1, x2, y2, color, width, lineStyle)
  return {
    x = { x1, x2 },
    y = { y1, y2 },
    tool = "pen",
    color = color,
    width = width or 1.6,
    fill = -1,
    lineStyle = lineStyle or "plain",
  }
end

local function addLine(strokes, x1, y1, x2, y2, color, width, lineStyle)
  table.insert(strokes, makeLine(x1, y1, x2, y2, color, width, lineStyle))
end

local function addArrow(strokes, x1, y1, x2, y2, color, width, headLen, lineStyle)
  addLine(strokes, x1, y1, x2, y2, color, width, lineStyle)
  local dx, dy = x2 - x1, y2 - y1
  local len = math.sqrt(dx * dx + dy * dy)
  if len < 1 then return end
  local ux, uy = dx / len, dy / len
  local h = headLen or 9.0
  local a = h * 0.40
  local bx, by = x2 - ux * h, y2 - uy * h
  local px, py = -uy * a, ux * a
  addPoly(strokes, { bx + px, by + py, x2, y2, bx - px, by - py }, color, width or 1.6, "plain")
end

local function addArc(strokes, cx, cy, r, aStart, aEnd, steps, color, width, lineStyle, fillAlpha)
  local xs, ys = {}, {}
  local n = steps or 32
  for i = 0, n do
    local a = aStart + (aEnd - aStart) * (i / n)
    table.insert(xs, cx + r * math.cos(a))
    table.insert(ys, cy + r * math.sin(a))
  end
  table.insert(strokes, {
    x = xs, y = ys, tool = "pen", color = color,
    width = width or 1.5, fill = fillAlpha or -1, lineStyle = lineStyle or "plain",
  })
end

local function addArcArrow(strokes, cx, cy, r, aStart, aEnd, color, width, headLen)
  addArc(strokes, cx, cy, r, aStart, aEnd, 24, color, width)
  local dir = (aEnd >= aStart) and 1 or -1
  local ex, ey = cx + r * math.cos(aEnd), cy + r * math.sin(aEnd)
  local tx, ty = -math.sin(aEnd) * dir, math.cos(aEnd) * dir
  local h = headLen or 6.5
  local a = h * 0.45
  local bx, by = ex - tx * h, ey - ty * h
  local px, py = -ty * a, tx * a
  addPoly(strokes, { bx + px, by + py, ex, ey, bx - px, by - py }, color, width or 1.5)
end

local function addEllipse(strokes, cx, cy, rx, ry, rotDeg, aStart, aEnd, steps, color, width, lineStyle, fillAlpha)
  local xs, ys = {}, {}
  local n = steps or 40
  local rad = math.rad(rotDeg or 0)
  local cr, sr = math.cos(rad), math.sin(rad)
  for i = 0, n do
    local a = aStart + (aEnd - aStart) * (i / n)
    local lx, ly = rx * math.cos(a), ry * math.sin(a)
    table.insert(xs, cx + lx * cr - ly * sr)
    table.insert(ys, cy + lx * sr + ly * cr)
  end
  table.insert(strokes, {
    x = xs, y = ys, tool = "pen", color = color,
    width = width or 1.5, fill = fillAlpha or -1, lineStyle = lineStyle or "plain",
  })
end

local function addDot(strokes, cx, cy, r, color)
  addArc(strokes, cx, cy, r or 2.8, 0, math.pi * 2, 14, color, 1.8, "plain", 255)
end

local function addRect(strokes, x, y, w, h, color, width, fillAlpha)
  addPoly(strokes, { x, y, x + w, y, x + w, y + h, x, y + h, x, y }, color, width or 1.6, "plain", fillAlpha or -1)
end

local function addRotatedRect(strokes, cx, cy, w, h, angleRad, color, width, fillAlpha)
  local hw, hh = w * 0.5, h * 0.5
  local ca, sa = math.cos(angleRad), math.sin(angleRad)
  local corners = { { -hw, -hh }, { hw, -hh }, { hw, hh }, { -hw, hh }, { -hw, -hh } }
  local pts = {}
  for _, p in ipairs(corners) do
    table.insert(pts, cx + p[1] * ca - p[2] * sa)
    table.insert(pts, cy + p[1] * sa + p[2] * ca)
  end
  addPoly(strokes, pts, color, width or 1.6, "plain", fillAlpha or -1)
end

local function addHatchedWall(strokes, x, y1, y2, side, color)
  addLine(strokes, x, y1, x, y2, color, 2.2)
  local s = side or -1
  for y = y1 + 4, y2 - 2, 7 do
    addLine(strokes, x, y, x + s * 7, y + 5, color, 1.1)
  end
end

local function addHatchedGround(strokes, x1, x2, y, color)
  addLine(strokes, x1, y, x2, y, color, 2.0)
  for x = x1 + 4, x2 - 4, 8 do
    addLine(strokes, x, y, x - 5, y + 6, color, 1.0)
  end
end

-- Typographie réelle Cambria Bold Italic + Indices mathématiques + Flèche vecteur nette
local function addMathText(texts, label, x, y, size, color, fontName)
  table.insert(texts, {
    text = label,
    font = { name = fontName or "Cambria Bold Italic", size = size or 13 },
    color = color,
    x = x,
    y = y,
  })
end

local function addSubText(texts, base, sub, x, y, size, color)
  local s = size or 13
  addMathText(texts, base, x, y, s, color, "Cambria Bold Italic")
  local dx = #base * s * 0.62
  addMathText(texts, sub, x + dx, y + s * 0.52, math.max(8, s * 0.68), color, "Cambria Bold")
end

local function addVecText(strokes, texts, base, sub, x, y, size, color)
  local s = size or 13
  if sub and #sub > 0 then
    addSubText(texts, base, sub, x, y, s, color)
  else
    addMathText(texts, base, x, y, s, color, "Cambria Bold Italic")
  end
  local hatW = math.max(10, #base * s * 0.68 + (sub and #sub > 0 and #sub * s * 0.32 or 0))
  addArrow(strokes, x + 1, y - 1, x + hatW, y - 1, color, 1.1, 3.6)
end

local function commitFigure(strokes, texts)
  app.clearSelection()
  local allRefs = {}
  if strokes and #strokes > 0 then
    local sRefs = app.addStrokes({ strokes = strokes, allowUndoRedoAction = "grouped" })
    if sRefs then
      for _, r in ipairs(sRefs) do table.insert(allRefs, r) end
    end
  end
  if texts and #texts > 0 then
    local tRefs = app.addTexts({ texts = texts, allowUndoRedoAction = "grouped" })
    if tRefs then
      for _, r in ipairs(tRefs) do table.insert(allRefs, r) end
    end
  end
  if #allRefs > 0 then
    app.addToSelection(allRefs)
    app.changeActionState("select-tool", app.C.Tool_selectRect)
  end
  app.refreshPage()
end

-- ---------------------------------------------------------------------
-- 1. Systèmes de Coordonnées & Bases (Mécanique du point §1-2)
-- ---------------------------------------------------------------------

function insertMec2D()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local ox, oy = cx - 55, cy + 50
  local s, t = {}, {}
  addArrow(s, ox - 25, oy, ox + 170, oy, C.ink, 1.9, 9)
  addArrow(s, ox, oy + 25, ox, oy - 160, C.ink, 1.9, 9)
  addArrow(s, ox, oy, ox + 46, oy, C.blue, 2.5, 8)
  addArrow(s, ox, oy, ox, oy - 46, C.green, 2.5, 8)
  addDot(s, ox, oy, 2.5, C.red)
  addMathText(t, "O", ox - 18, oy + 4, 13, C.ink, "Cambria Bold")
  addMathText(t, "x", ox + 173, oy + 2, 13, C.ink)
  addMathText(t, "y", ox - 18, oy - 168, 13, C.ink)
  addVecText(s, t, "i", nil, ox + 22, oy + 8, 12, C.blue)
  addVecText(s, t, "j", nil, ox - 18, oy - 34, 12, C.green)
  commitFigure(s, t)
end

function insertMec3D()
  local C = getThemeColors()
  local ox, oy = getCenter()
  local s, t = {}, {}
  addArrow(s, ox, oy, ox - 92, oy + 64, C.blue, 1.9, 9)
  addArrow(s, ox, oy, ox + 140, oy, C.green, 1.9, 9)
  addArrow(s, ox, oy, ox, oy - 140, C.ink, 1.9, 9)
  addArrow(s, ox, oy, ox - 34, oy + 23.6, C.blue, 2.5, 7)
  addArrow(s, ox, oy, ox + 42, oy, C.green, 2.5, 7)
  addArrow(s, ox, oy, ox, oy - 42, C.red, 2.5, 7)
  addDot(s, ox, oy, 2.5, C.ink)
  addMathText(t, "O", ox - 18, oy - 18, 13, C.ink, "Cambria Bold")
  addMathText(t, "x", ox - 104, oy + 62, 13, C.blue)
  addMathText(t, "y", ox + 144, oy - 10, 13, C.green)
  addMathText(t, "z", ox - 16, oy - 150, 13, C.ink)
  addVecText(s, t, "i", nil, ox - 36, oy + 28, 12, C.blue)
  addVecText(s, t, "j", nil, ox + 20, oy + 8, 12, C.green)
  addVecText(s, t, "k", nil, ox - 20, oy - 34, 12, C.red)
  commitFigure(s, t)
end

function insertMecPolaire()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local ox, oy = cx - 75, cy + 55
  local r = 138
  local th = math.rad(38)
  local mx, my = ox + r * math.cos(th), oy - r * math.sin(th)
  local ux, uy = math.cos(th), -math.sin(th)
  local tx, ty = -math.sin(th), -math.cos(th)
  local s, t = {}, {}
  addArrow(s, ox - 20, oy, ox + 185, oy, C.ink, 1.8, 9)
  addArrow(s, ox, oy + 20, ox, oy - 165, C.ink, 1.8, 9)
  addArc(s, ox, oy, r, -math.pi * 0.45, 0.08, 36, C.muted, 1.2, "dash")
  addLine(s, ox, oy, mx, my, C.blue, 2.1)
  addArrow(s, mx, my, mx + ux * 46, my + uy * 46, C.red, 2.3, 8)
  addArrow(s, mx, my, mx + tx * 46, my + ty * 46, C.green, 2.3, 8)
  addArcArrow(s, ox, oy, 46, 0, -th, C.amber, 1.6, 6)
  addDot(s, mx, my, 3.2, C.red)
  addMathText(t, "O", ox - 18, oy + 4, 13, C.ink, "Cambria Bold")
  addMathText(t, "r", ox + r * 0.48 * ux - 14, oy + r * 0.48 * uy - 18, 13, C.blue)
  addMathText(t, "θ", ox + 55, oy - 26, 13, C.amber)
  addMathText(t, "M", mx - 18, my - 20, 13, C.ink, "Cambria Bold")
  addVecText(s, t, "e", "r", mx + ux * 48, my + uy * 48 - 10, 12, C.red)
  addVecText(s, t, "e", "θ", mx + tx * 48 - 20, my + ty * 48 - 18, 12, C.green)
  commitFigure(s, t)
end

function insertMecCylindrique()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local ox, oy = cx - 5, cy + 48
  local mx, my = ox + 78, oy - 96
  local hx, hy = ox + 78, oy + 24
  local s, t = {}, {}
  addEllipse(s, ox, oy - 108, 86, 25, 0, 0, math.pi * 2, 40, C.muted, 1.2, "dash")
  addEllipse(s, ox, oy + 12, 86, 25, 0, 0, math.pi * 2, 40, C.muted, 1.2, "dash")
  addLine(s, ox - 86, oy - 108, ox - 86, oy + 12, C.muted, 1.2, "dash")
  addLine(s, ox + 86, oy - 108, ox + 86, oy + 12, C.muted, 1.2, "dash")
  addArrow(s, ox, oy, ox - 84, oy + 56, C.ink, 1.8, 9)
  addArrow(s, ox, oy, ox + 135, oy, C.ink, 1.8, 9)
  addArrow(s, ox, oy, ox, oy - 155, C.ink, 1.8, 9)
  addLine(s, ox, oy, hx, hy, C.blue, 2.0)
  addLine(s, hx, hy, mx, my, C.green, 2.0, "dash")
  addLine(s, ox, oy - 120, mx, my, C.muted, 1.2, "dot")
  local ux, uy = 78 / 81.6, 24 / 81.6
  local tx, ty = 0.55, -0.58
  addArrow(s, mx, my, mx + ux * 36, my + uy * 36, C.red, 2.2, 7)
  addArrow(s, mx, my, mx + tx * 36, my + ty * 36, C.amber, 2.2, 7)
  addArrow(s, mx, my, mx, my - 38, C.purple, 2.2, 7)
  addArcArrow(s, ox, oy, 32, math.rad(146), math.rad(17), C.amber, 1.5, 5.5)
  addDot(s, mx, my, 3.2, C.red)
  addMathText(t, "O", ox - 16, oy - 16, 12, C.ink, "Cambria Bold")
  addMathText(t, "x", ox - 96, oy + 56, 12, C.ink)
  addMathText(t, "y", ox + 140, oy - 8, 12, C.ink)
  addMathText(t, "z", ox - 15, oy - 164, 12, C.ink)
  addMathText(t, "r", ox + 38, oy + 16, 12, C.blue)
  addMathText(t, "θ", ox + 26, oy + 28, 12, C.amber)
  addMathText(t, "M", mx - 18, my - 14, 12, C.ink, "Cambria Bold")
  addVecText(s, t, "e", "r", mx + ux * 38, my + uy * 38 - 6, 11, C.red)
  addVecText(s, t, "e", "θ", mx + tx * 38, my + ty * 38 - 10, 11, C.amber)
  addVecText(s, t, "e", "z", mx + 6, my - 44, 11, C.purple)
  commitFigure(s, t)
end

function insertMecSpherique()
  local C = getThemeColors()
  local ox, oy = getCenter()
  local R = 112
  local mx, my = ox + 58, oy - 64
  local hx, hy = ox + 58, oy + 28
  local s, t = {}, {}
  addArc(s, ox, oy, R, 0, math.pi * 2, 48, C.muted, 1.2, "dash")
  addEllipse(s, ox, oy, R, 34, 0, 0, math.pi * 2, 40, C.muted, 1.2, "dash")
  addArrow(s, ox, oy, ox - 86, oy + 56, C.ink, 1.8, 9)
  addArrow(s, ox, oy, ox + 138, oy, C.ink, 1.8, 9)
  addArrow(s, ox, oy, ox, oy - 145, C.ink, 1.8, 9)
  addLine(s, ox, oy, mx, my, C.red, 2.2)
  addLine(s, ox, oy, hx, hy, C.blue, 1.7, "dash")
  addLine(s, hx, hy, mx, my, C.muted, 1.3, "dot")
  addArcArrow(s, ox, oy, 38, -math.pi * 0.5, -0.82, C.green, 1.6, 5.5)
  addArcArrow(s, ox, oy, 32, math.rad(145), math.rad(26), C.amber, 1.6, 5.5)
  local erx, ery = 0.67, -0.74
  local etx, ety = 0.56, 0.50
  local epx, epy = 0.58, -0.45
  addArrow(s, mx, my, mx + erx * 38, my + ery * 38, C.red, 2.2, 7)
  addArrow(s, mx, my, mx + etx * 34, my + ety * 34, C.green, 2.2, 7)
  addArrow(s, mx, my, mx + epx * 34, my + epy * 34, C.purple, 2.2, 7)
  addDot(s, mx, my, 3.2, C.red)
  addMathText(t, "O", ox - 16, oy - 16, 12, C.ink, "Cambria Bold")
  addMathText(t, "x", ox - 98, oy + 54, 12, C.ink)
  addMathText(t, "y", ox + 142, oy - 8, 12, C.ink)
  addMathText(t, "z", ox - 16, oy - 154, 12, C.ink)
  addMathText(t, "r", ox + 22, oy - 38, 12, C.red)
  addMathText(t, "θ", ox + 10, oy - 50, 12, C.green)
  addMathText(t, "φ", ox + 16, oy + 30, 12, C.amber)
  addMathText(t, "M", mx - 18, my - 14, 12, C.ink, "Cambria Bold")
  addVecText(s, t, "e", "r", mx + erx * 40, my + ery * 40 - 8, 11, C.red)
  addVecText(s, t, "e", "θ", mx + etx * 36, my + ety * 36, 11, C.green)
  addVecText(s, t, "e", "φ", mx + epx * 36, my + epy * 36 - 8, 11, C.purple)
  commitFigure(s, t)
end

function insertMecFrenet()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local s, t = {}, {}
  local pts = {}
  for i = 0, 44 do
    local u = i / 44
    local x = cx - 125 + u * 250
    local y = cy + 35 - 95 * math.sin(math.pi * u)
    table.insert(pts, x)
    table.insert(pts, y)
  end
  addPoly(s, pts, C.ink, 2.1)
  local mx, my = cx - 15, cy - 58
  local slope = -95 * math.pi / 250 * math.cos(math.pi * 0.44)
  local norm = math.sqrt(1 + slope * slope)
  local tx, ty = 1 / norm, slope / norm
  local nx, ny = -ty, tx
  if ny < 0 then nx, ny = -nx, -ny end
  addArrow(s, mx, my, mx + tx * 68, my + ty * 68, C.blue, 2.4, 9)
  addArrow(s, mx, my, mx + nx * 64, my + ny * 64, C.green, 2.4, 9)
  local ax, ay = mx + tx * 45 + nx * 52, my + ty * 45 + ny * 52
  addArrow(s, mx, my, ax, ay, C.red, 2.2, 8)
  addLine(s, mx + tx * 45, my + ty * 45, ax, ay, C.red, 1.2, "dash")
  addLine(s, mx + nx * 52, my + ny * 52, ax, ay, C.red, 1.2, "dash")
  addDot(s, mx, my, 3.2, C.red)
  addMathText(t, "M", mx - 14, my - 22, 13, C.ink, "Cambria Bold")
  addVecText(s, t, "T", nil, mx + tx * 72, my + ty * 72 - 12, 13, C.blue)
  addVecText(s, t, "N", nil, mx + nx * 64 - 20, my + ny * 64 - 4, 13, C.green)
  addVecText(s, t, "a", nil, ax + 6, ay - 6, 13, C.red)
  commitFigure(s, t)
end

-- ---------------------------------------------------------------------
-- 2. Dynamique du Point, Énergie, Kepler, Chocs
-- ---------------------------------------------------------------------

function insertMecBalistique()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local ox, oy = cx - 115, cy + 68
  local s, t = {}, {}
  addArrow(s, ox - 18, oy, ox + 245, oy, C.ink, 1.8, 9)
  addArrow(s, ox, oy + 18, ox, oy - 155, C.ink, 1.8, 9)
  local L = 205
  local pts = {}
  for i = 0, 40 do
    local x = (i / 40) * L
    local y = 4 * 110 * (x / L) * (1 - x / L)
    table.insert(pts, ox + x)
    table.insert(pts, oy - y)
  end
  addPoly(s, pts, C.blue, 2.1, "dash")
  addArrow(s, ox, oy, ox + 58, oy - 122, C.red, 2.3, 9)
  addArc(s, ox, oy, 38, -math.atan2(122, 58), 0, 20, C.amber, 1.5)
  local sx, sy = ox + L * 0.5, oy - 110
  addLine(s, sx, sy, sx, oy, C.green, 1.3, "dot")
  addArrow(s, ox + 190, oy - 125, ox + 190, oy - 85, C.purple, 2.1, 8)
  addDot(s, sx, sy, 2.8, C.green)
  addMathText(t, "O", ox - 16, oy + 4, 12, C.ink, "Cambria Bold")
  addMathText(t, "x", ox + 248, oy - 2, 13, C.ink)
  addMathText(t, "z", ox - 16, oy - 162, 13, C.ink)
  addVecText(s, t, "v", "0", ox + 60, oy - 126, 12, C.red)
  addMathText(t, "α", ox + 42, oy - 24, 13, C.amber)
  addMathText(t, "S", sx - 6, sy - 20, 12, C.green, "Cambria Bold")
  addVecText(s, t, "g", nil, ox + 198, oy - 112, 12, C.purple)
  commitFigure(s, t)
end

function insertMecPotentiel()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local ox, oy = cx - 125, cy + 65
  local s, t = {}, {}
  addArrow(s, ox - 12, oy, ox + 255, oy, C.ink, 1.8, 9)
  addArrow(s, ox, oy + 14, ox, oy - 165, C.ink, 1.8, 9)
  local pts = {}
  for i = 0, 56 do
    local u = -1.65 + (i / 56) * 3.3
    local val = 0.25 * (u^4) - 0.9 * (u^2) + 0.12 * u + 1.05
    local px = ox + 18 + (i / 56) * 212
    local py = oy - val * 62
    table.insert(pts, px)
    table.insert(pts, py)
  end
  addPoly(s, pts, C.blue, 2.3)
  local emY = oy - 64
  addLine(s, ox, emY, ox + 235, emY, C.red, 1.6, "dash")
  addSubText(t, "E", "p", ox - 28, oy - 168, 12, C.blue)
  addMathText(t, "x", ox + 258, oy - 2, 13, C.ink)
  addSubText(t, "E", "m", ox + 206, emY - 18, 12, C.red)
  addSubText(t, "x", "1", ox + 36, oy + 6, 11, C.ink)
  addSubText(t, "x", "2", ox + 178, oy + 6, 11, C.ink)
  commitFigure(s, t)
end

function insertMecKepler()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local a, b = 122, 76
  local fDist = math.sqrt(a * a - b * b)
  local fx, fy = cx - fDist, cy
  local s, t = {}, {}
  addEllipse(s, cx, cy, a, b, 0, 0, math.pi * 2, 52, C.blue, 2.0)
  addLine(s, cx - a, cy, cx + a, cy, C.muted, 1.1, "dash")
  addLine(s, cx, cy - b, cx, cy + b, C.muted, 1.1, "dash")
  addDot(s, fx, fy, 5.2, C.amber)
  local th = math.rad(46)
  local mx, my = cx + a * math.cos(th), cy - b * math.sin(th)
  local dx, dy = fx - mx, fy - my
  local dLen = math.sqrt(dx * dx + dy * dy)
  local ux, uy = dx / dLen, dy / dLen
  addLine(s, fx, fy, mx, my, C.muted, 1.3, "dot")
  addArrow(s, mx, my, mx + ux * 58, my + uy * 58, C.red, 2.3, 8)
  local tx, ty = -a * math.sin(th), -b * math.cos(th)
  local tLen = math.sqrt(tx * tx + ty * ty)
  addArrow(s, mx, my, mx + (tx / tLen) * 50, my + (ty / tLen) * 50, C.green, 2.2, 8)
  addDot(s, mx, my, 3.5, C.red)
  addMathText(t, "O", fx - 6, fy + 10, 13, C.amber, "Cambria Bold")
  addMathText(t, "M", mx + 6, my - 18, 13, C.ink, "Cambria Bold")
  addMathText(t, "a", cx + a * 0.45, cy + 4, 12, C.muted)
  addMathText(t, "b", cx - 15, cy - b * 0.5, 12, C.muted)
  addVecText(s, t, "F", nil, mx + ux * 60 - 16, my + uy * 60 + 4, 12, C.red)
  addVecText(s, t, "v", nil, mx + (tx / tLen) * 52 - 14, my + (ty / tLen) * 52 - 14, 12, C.green)
  commitFigure(s, t)
end

function insertMecChoc()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local s, t = {}, {}
  local y1 = cy - 48
  addDot(s, cx - 90, y1, 9, C.blue)
  addArrow(s, cx - 76, y1, cx - 20, y1, C.blue, 2.2, 8)
  addDot(s, cx + 20, y1, 9, C.red)
  addArrow(s, cx + 34, y1, cx + 68, y1, C.red, 2.0, 8)
  addSubText(t, "m", "1", cx - 102, y1 + 12, 12, C.blue)
  addVecText(s, t, "v", "1", cx - 58, y1 - 24, 12, C.blue)
  addSubText(t, "m", "2", cx + 10, y1 + 12, 12, C.red)
  addVecText(s, t, "v", "2", cx + 44, y1 - 24, 12, C.red)
  addLine(s, cx - 110, cy + 4, cx + 110, cy + 4, C.muted, 1.2, "dash")
  local ox, oy = cx - 20, cy + 55
  addLine(s, ox - 85, oy, ox + 125, oy, C.muted, 1.2, "dashdot")
  addArrow(s, ox - 80, oy, ox - 10, oy, C.ink, 2.0, 8)
  addArrow(s, ox, oy, ox + 82, oy - 48, C.blue, 2.2, 8)
  addArrow(s, ox, oy, ox + 75, oy + 44, C.red, 2.2, 8)
  addArc(s, ox, oy, 32, -math.atan2(48, 82), 0, 16, C.blue, 1.3)
  addArc(s, ox, oy, 28, 0, math.atan2(44, 75), 16, C.red, 1.3)
  addDot(s, ox, oy, 3, C.ink)
  addVecText(s, t, "v'", "1", ox + 86, oy - 54, 12, C.blue)
  addVecText(s, t, "v'", "2", ox + 78, oy + 36, 12, C.red)
  addSubText(t, "θ", "1", ox + 36, oy - 18, 11, C.blue)
  addSubText(t, "θ", "2", ox + 32, oy + 6, 11, C.red)
  commitFigure(s, t)
end

-- ---------------------------------------------------------------------
-- 3. Oscillateurs Harmoniques, Amortis & Résonance (Tawsif §7-9)
-- ---------------------------------------------------------------------

function insertMecRessort()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local wx = cx - 125
  local y0 = cy - 10
  local s, t = {}, {}
  addHatchedWall(s, wx, y0 - 40, y0 + 36, -1, C.ink)
  addHatchedGround(s, wx - 4, wx + 255, y0 + 26, C.muted)
  local xStart = wx + 18
  local xEnd = wx + 138
  addLine(s, wx, y0, xStart, y0, C.blue, 2.0)
  local coils = 9
  local pts = { xStart, y0 }
  for i = 1, coils * 2 - 1 do
    local px = xStart + (xEnd - xStart) * (i / (coils * 2))
    local py = y0 + ((i % 2 == 1) and -13 or 13)
    table.insert(pts, px)
    table.insert(pts, py)
  end
  table.insert(pts, xEnd)
  table.insert(pts, y0)
  addPoly(s, pts, C.blue, 1.9)
  addLine(s, xEnd, y0, xEnd + 16, y0, C.blue, 2.0)
  local bx = xEnd + 16
  addRect(s, bx, y0 - 22, 46, 44, C.red, 2.2, 20)
  addArrow(s, bx, y0 - 30, bx - 44, y0 - 30, C.green, 2.0, 8)
  addArrow(s, wx + 20, y0 + 50, wx + 250, y0 + 50, C.ink, 1.7, 9)
  addLine(s, bx + 23, y0 + 22, bx + 23, y0 + 55, C.muted, 1.2, "dot")
  addMathText(t, "k", (xStart + xEnd) * 0.5 - 5, y0 - 34, 13, C.blue)
  addMathText(t, "m", bx + 16, y0 - 8, 13, C.red)
  addVecText(s, t, "T", nil, bx - 28, y0 - 48, 12, C.green)
  addMathText(t, "x", wx + 254, y0 + 42, 13, C.ink)
  addMathText(t, "O", cx - 10, y0 + 56, 12, C.muted, "Cambria Bold")
  commitFigure(s, t)
end

function insertMecAmorti()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local ox, oy = cx - 125, cy + 5
  local s, t = {}, {}
  addArrow(s, ox - 10, oy, ox + 255, oy, C.ink, 1.7, 9)
  addArrow(s, ox, oy + 78, ox, oy - 95, C.ink, 1.7, 9)
  local oscPts, envTop, envBot, critPts = {}, {}, {}, {}
  for i = 0, 72 do
    local u = (i / 72) * 235
    local env = 74 * math.exp(-u * 0.015)
    local xVal = env * math.cos(u * 0.14)
    local crit = 74 * (1 + u * 0.04) * math.exp(-u * 0.04)
    table.insert(oscPts, ox + u); table.insert(oscPts, oy - xVal)
    table.insert(envTop, ox + u); table.insert(envTop, oy - env)
    table.insert(envBot, ox + u); table.insert(envBot, oy + env)
    table.insert(critPts, ox + u); table.insert(critPts, oy - crit)
  end
  addPoly(s, oscPts, C.blue, 2.2)
  addPoly(s, envTop, C.red, 1.2, "dash")
  addPoly(s, envBot, C.red, 1.2, "dash")
  addPoly(s, critPts, C.green, 1.7, "dashdot")
  addMathText(t, "x(t)", ox - 30, oy - 100, 12, C.ink)
  addMathText(t, "t", ox + 258, oy - 2, 13, C.ink)
  addMathText(t, "T", ox + 36, oy - 82, 12, C.blue)
  commitFigure(s, t)
end

function insertMecResonance()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local ox, oy = cx - 125, cy + 70
  local s, t = {}, {}
  addArrow(s, ox - 12, oy, ox + 250, oy, C.ink, 1.8, 9)
  addArrow(s, ox, oy + 14, ox, oy - 168, C.ink, 1.8, 9)
  local qHigh, qLow = {}, {}
  for i = 0, 65 do
    local u = 0.05 + (i / 65) * 2.3
    local ampH = 38 / math.sqrt((1 - u * u)^2 + (0.28 * u)^2)
    local ampL = 38 / math.sqrt((1 - u * u)^2 + (0.95 * u)^2)
    local px = ox + (i / 65) * 228
    table.insert(qHigh, px); table.insert(qHigh, oy - ampH)
    table.insert(qLow, px);  table.insert(qLow, oy - ampL)
  end
  addPoly(s, qHigh, C.red, 2.3)
  addPoly(s, qLow, C.blue, 1.9, "dash")
  local wrx = ox + (0.95 / 2.3) * 228
  addLine(s, wrx, oy, wrx, oy - 138, C.muted, 1.2, "dot")
  addSubText(t, "X", "m", ox - 30, oy - 170, 12, C.ink)
  addMathText(t, "ω", ox + 254, oy - 2, 13, C.ink)
  addSubText(t, "ω", "r", wrx - 8, oy + 6, 12, C.red)
  addMathText(t, "Q > 1", wrx + 22, oy - 128, 12, C.red)
  commitFigure(s, t)
end

-- ---------------------------------------------------------------------
-- 4. Mécanique du Solide, Coulomb, Euler, Coriolis, Pendules, Poulie
-- ---------------------------------------------------------------------

function insertMecPlanCoulomb()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local ax, ay = cx - 130, cy + 75
  local bx, by = cx + 115, cy + 75
  local tx, ty = cx + 115, cy - 66
  local ang = -math.atan2(141, 245)
  local s, t = {}, {}
  addPoly(s, { ax, ay, bx, by, tx, ty, ax, ay }, C.ink, 2.1, "plain", 14)
  local mx = (ax + tx) * 0.52
  local my = (ay + ty) * 0.52
  local ux, uy = math.cos(ang), math.sin(ang)
  local nx, ny = math.sin(ang), -math.cos(ang)
  local bCx, bCy = mx + nx * 16, my + ny * 16
  addRotatedRect(s, bCx, bCy, 48, 30, ang, C.blue, 2.1, 22)
  addArrow(s, bCx, bCy, bCx, bCy + 76, C.red, 2.3, 8)
  addArrow(s, mx, my, mx + nx * 64, my + ny * 64, C.green, 2.2, 8)
  addArrow(s, mx, my, mx + ux * 36, my + uy * 36, C.amber, 2.2, 8)
  local phi = math.rad(22)
  local c1x, c1y = nx * math.cos(phi) - ny * math.sin(phi), nx * math.sin(phi) + ny * math.cos(phi)
  local c2x, c2y = nx * math.cos(-phi) - ny * math.sin(-phi), nx * math.sin(-phi) + ny * math.cos(-phi)
  addLine(s, mx, my, mx + c1x * 74, my + c1y * 74, C.purple, 1.4, "dash")
  addLine(s, mx, my, mx + c2x * 74, my + c2y * 74, C.purple, 1.4, "dash")
  addArc(s, ax, ay, 48, ang, 0, 18, C.amber, 1.5)
  addDot(s, bCx, bCy, 2.6, C.red)
  addMathText(t, "α", ax + 54, ay - 22, 13, C.amber)
  addMathText(t, "φ", mx + c1x * 58 - 10, my + c1y * 58 - 20, 12, C.purple)
  addVecText(s, t, "P", nil, bCx + 8, bCy + 64, 12, C.red)
  addVecText(s, t, "R", "N", mx + nx * 68 - 22, my + ny * 68 - 16, 12, C.green)
  addVecText(s, t, "R", "T", mx + ux * 40, my + uy * 40 - 6, 12, C.amber)
  commitFigure(s, t)
end

function insertMecRotationAxe()
  local C = getThemeColors()
  local ox, oy = getCenter()
  local s, t = {}, {}
  addLine(s, ox, oy + 100, ox, oy - 115, C.ink, 2.0, "dashdot")
  addEllipse(s, ox, oy + 12, 95, 32, 0, 0, math.pi * 2, 44, C.blue, 2.0, "plain", 16)
  addEllipse(s, ox, oy - 12, 95, 32, 0, 0, math.pi * 2, 44, C.blue, 1.5, "dash")
  addArcArrow(s, ox, oy - 75, 24, math.rad(150), math.rad(385), C.red, 2.0, 6.5)
  local mx, my = ox + 72, oy + 32
  addLine(s, ox, oy + 12, mx, my, C.muted, 1.4, "dot")
  addArrow(s, mx, my, mx + 44, my - 34, C.green, 2.3, 8)
  addDot(s, mx, my, 3.2, C.red)
  addDot(s, ox, oy + 12, 3.0, C.ink)
  addMathText(t, "(Δ)", ox - 30, oy - 120, 13, C.ink, "Cambria Bold")
  addVecText(s, t, "ω", nil, ox + 28, oy - 88, 13, C.red)
  addMathText(t, "r", ox + 32, oy + 24, 12, C.muted)
  addMathText(t, "M", mx + 8, my + 6, 12, C.ink, "Cambria Bold")
  addVecText(s, t, "v", nil, mx + 46, my - 42, 12, C.green)
  commitFigure(s, t)
end

function insertMecSolideRef()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local ox, oy = cx - 105, cy + 68
  local gx, gy = cx + 22, cy - 12
  local mx, my = cx + 82, cy - 54
  local s, t = {}, {}
  addArrow(s, ox, oy, ox + 115, oy, C.ink, 1.7, 8)
  addArrow(s, ox, oy, ox, oy - 115, C.ink, 1.7, 8)
  addArrow(s, ox, oy, ox - 48, oy + 32, C.ink, 1.7, 8)
  addPoly(s, {
    cx - 28, cy - 42,  cx + 25, cy - 82,  cx + 95, cy - 72,
    cx + 118, cy - 22, cx + 88, cy + 32,  cx + 18, cy + 36,
    cx - 32, cy + 6,   cx - 28, cy - 42
  }, C.blue, 2.1, "plain", 16)
  addArrow(s, ox, oy, gx, gy, C.red, 2.0, 8)
  addArrow(s, gx, gy, mx, my, C.green, 2.1, 8)
  addArrow(s, ox, oy, mx, my, C.amber, 1.5, 7, "dash")
  addDot(s, gx, gy, 3.6, C.red)
  addDot(s, mx, my, 3.2, C.green)
  addMathText(t, "O", ox - 16, oy - 14, 12, C.ink, "Cambria Bold")
  addMathText(t, "G", gx - 16, gy + 4, 13, C.red, "Cambria Bold")
  addMathText(t, "M", mx + 6, my - 14, 12, C.green, "Cambria Bold")
  addMathText(t, "r*", (gx + mx) * 0.5 - 12, (gy + my) * 0.5 - 20, 13, C.green)
  addMathText(t, "(S)", cx + 85, cy + 20, 12, C.blue, "Cambria Bold")
  commitFigure(s, t)
end

function insertMecEuler()
  local C = getThemeColors()
  local ox, oy = getCenter()
  local s, t = {}, {}
  addEllipse(s, ox, oy, 110, 38, 0, 0, math.pi * 2, 44, C.blue, 1.6)
  addEllipse(s, ox, oy, 110, 38, 28, 0, math.pi * 2, 44, C.red, 1.6, "dash")
  addArrow(s, ox, oy + 40, ox, oy - 128, C.ink, 1.9, 9)
  addArrow(s, ox, oy, ox + 70, oy - 108, C.red, 2.2, 9)
  addArrow(s, ox - 85, oy + 52, ox + 110, oy - 68, C.green, 2.0, 9)
  addArrow(s, ox, oy, ox + 130, oy, C.muted, 1.6, 8)
  addArcArrow(s, ox, oy, 48, -math.pi * 0.5, -math.atan2(108, 70), C.red, 1.7, 5.5)
  addArcArrow(s, ox, oy, 52, 0, -math.atan2(68, 110), C.green, 1.7, 5.5)
  addArcArrow(s, ox + 45, oy - 68, 22, math.rad(140), math.rad(380), C.purple, 1.7, 5)
  addMathText(t, "Z", ox - 16, oy - 138, 13, C.ink, "Cambria Bold")
  addMathText(t, "z", ox + 74, oy - 116, 13, C.red)
  addMathText(t, "u", ox + 114, oy - 74, 13, C.green)
  addMathText(t, "X", ox + 134, oy - 8, 12, C.muted, "Cambria Bold")
  addMathText(t, "θ", ox + 16, oy - 70, 13, C.red)
  addMathText(t, "ψ", ox + 54, oy - 24, 13, C.green)
  addMathText(t, "φ", ox + 68, oy - 80, 13, C.purple)
  commitFigure(s, t)
end

function insertMecCoriolis()
  local C = getThemeColors()
  local ox, oy = getCenter()
  local s, t = {}, {}
  addEllipse(s, ox, oy, 115, 76, 0, 0, math.pi * 2, 48, C.blue, 1.8, "plain", 14)
  addArrow(s, ox, oy, ox, oy - 112, C.ink, 1.8, 9)
  addArcArrow(s, ox, oy - 74, 26, math.rad(150), math.rad(385), C.green, 1.9, 6)
  local mx, my = ox + 55, oy + 14
  addLine(s, ox, oy, mx, my, C.muted, 1.3, "dash")
  addArrow(s, mx, my, mx + 46, my + 12, C.blue, 2.3, 8)
  addArrow(s, mx, my, mx - 18, my + 48, C.red, 2.3, 8)
  addArrow(s, mx, my, mx + 52, my - 26, C.amber, 2.0, 8, "dash")
  addDot(s, mx, my, 3.2, C.ink)
  addVecText(s, t, "Ω", nil, ox + 28, oy - 96, 13, C.green)
  addMathText(t, "M", mx - 16, my - 18, 12, C.ink, "Cambria Bold")
  addVecText(s, t, "v", "r", mx + 50, my + 4, 12, C.blue)
  addVecText(s, t, "F", "c", mx - 16, my + 50, 12, C.red)
  addVecText(s, t, "F", "e", mx + 54, my - 36, 12, C.amber)
  commitFigure(s, t)
end

function insertMecPenduleSimple()
  local C = getThemeColors()
  local ox, oy = getCenter()
  oy = oy - 65
  local l = 132
  local th = math.rad(28)
  local mx, my = ox + l * math.sin(th), oy + l * math.cos(th)
  local s, t = {}, {}
  addHatchedGround(s, ox - 55, ox + 55, oy, C.ink)
  addLine(s, ox, oy, ox, oy + l + 22, C.muted, 1.2, "dash")
  addLine(s, ox, oy, mx, my, C.blue, 2.2)
  addArc(s, ox, oy, 46, math.pi * 0.5 - th, math.pi * 0.5, 18, C.amber, 1.6)
  addDot(s, mx, my, 9, C.red)
  addArrow(s, mx, my, mx, my + 60, C.red, 2.2, 8)
  addArrow(s, mx, my, mx - 54 * math.sin(th), my - 54 * math.cos(th), C.green, 2.2, 8)
  addMathText(t, "O", ox - 18, oy + 6, 12, C.ink, "Cambria Bold")
  addMathText(t, "l", (ox + mx) * 0.5 + 10, (oy + my) * 0.5 - 8, 13, C.blue)
  addMathText(t, "θ", ox + 10, oy + 50, 13, C.amber)
  addMathText(t, "m", mx + 12, my - 6, 12, C.red)
  addVecText(s, t, "P", nil, mx + 6, my + 48, 12, C.red)
  addVecText(s, t, "T", nil, mx - 48, my - 56, 12, C.green)
  commitFigure(s, t)
end

function insertMecPendulePesant()
  local C = getThemeColors()
  local ox, oy = getCenter()
  oy = oy - 60
  local th = math.rad(26)
  local s, t = {}, {}
  addHatchedGround(s, ox - 52, ox + 52, oy, C.ink)
  addLine(s, ox, oy, ox, oy + 148, C.muted, 1.2, "dash")
  local sc, cs = math.sin(th), math.cos(th)
  local function rotPt(u, v)
    return ox + u * cs + v * sc, oy + v * cs - u * sc
  end
  local poly = {}
  local raw = { {0,-10}, {22,12}, {32,75}, {20,128}, {-2,135}, {-22,110}, {-22,30}, {0,-10} }
  for _, p in ipairs(raw) do
    local x, y = rotPt(p[1], p[2])
    table.insert(poly, x); table.insert(poly, y)
  end
  addPoly(s, poly, C.blue, 2.0, "plain", 18)
  local gx, gy = rotPt(4, 78)
  addLine(s, ox, oy, gx, gy, C.muted, 1.3, "dot")
  addArc(s, ox, oy, 42, math.pi * 0.5 - th, math.pi * 0.5, 18, C.amber, 1.6)
  addDot(s, ox, oy, 3.5, C.ink)
  addDot(s, gx, gy, 3.8, C.red)
  addArrow(s, gx, gy, gx, gy + 58, C.red, 2.2, 8)
  addArrow(s, ox, oy, ox - 20, oy - 40, C.green, 2.0, 8)
  addMathText(t, "O", ox - 18, oy + 6, 12, C.ink, "Cambria Bold")
  addMathText(t, "G", gx - 18, gy - 8, 13, C.red, "Cambria Bold")
  addMathText(t, "θ", ox + 8, oy + 46, 12, C.amber)
  addVecText(s, t, "P", nil, gx + 6, gy + 48, 12, C.red)
  addVecText(s, t, "R", nil, ox - 34, oy - 56, 12, C.green)
  commitFigure(s, t)
end

function insertMecPoulie()
  local C = getThemeColors()
  local cx, cy = getCenter()
  local py = cy - 45
  local R = 32
  local s, t = {}, {}
  addHatchedGround(s, cx - 50, cx + 50, py - 50, C.ink)
  addLine(s, cx, py - 50, cx, py, C.ink, 2.2)
  addArc(s, cx, py, R, 0, math.pi * 2, 36, C.ink, 2.2, "plain", 16)
  addArcArrow(s, cx, py, R - 10, math.rad(-140), math.rad(10), C.amber, 1.6, 5)
  local lx, rx = cx - R, cx + R
  addLine(s, lx, py, lx, py + 82, C.muted, 1.7)
  addLine(s, rx, py, rx, py + 115, C.muted, 1.7)
  addRect(s, lx - 18, py + 82, 36, 36, C.blue, 2.0, 20)
  addRect(s, rx - 18, py + 115, 36, 36, C.red, 2.0, 20)
  addArrow(s, lx, py + 82, lx, py + 44, C.green, 2.0, 7)
  addArrow(s, rx, py + 115, rx, py + 77, C.green, 2.0, 7)
  addArrow(s, lx, py + 118, lx, py + 154, C.blue, 2.0, 7)
  addArrow(s, rx, py + 151, rx, py + 188, C.red, 2.0, 7)
  addDot(s, cx, py, 3, C.ink)
  addMathText(t, "J, R", cx + 38, py - 14, 12, C.amber)
  addSubText(t, "m", "1", lx - 11, py + 92, 12, C.blue)
  addSubText(t, "m", "2", rx - 11, py + 125, 12, C.red)
  addVecText(s, t, "T", "1", lx - 32, py + 52, 11, C.green)
  addVecText(s, t, "T", "2", rx + 10, py + 86, 11, C.green)
  addVecText(s, t, "P", "1", lx + 8, py + 144, 11, C.blue)
  addVecText(s, t, "P", "2", rx + 8, py + 178, 11, C.red)
  commitFigure(s, t)
end

-- ---------------------------------------------------------------------
-- 5. Lignes Scientifiques Mécaniques
-- ---------------------------------------------------------------------

function setLineAxis()
  app.changeActionState("select-tool", app.C.Tool_pen)
  app.changeActionState("tool-pen-line-style", "cust: 14 5 2 5")
end

function setLineProj()
  app.changeActionState("select-tool", app.C.Tool_pen)
  app.changeActionState("tool-pen-line-style", "cust: 1.5 4.5")
end
