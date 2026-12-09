(function () {
  "use strict";

  const INSTALLER_META = {
    sizeLabel: "123.6 Mo (129566012 octets)",
    sha256: "1950148C53D2CD6B5409E2250B593B9AB47E707DDA4A92C1677B9711ABF95C74",
  };

  const WIZARD_STEPS = [
    {
      title: "1. Welcome to Sersif Board Setup",
      desc: "L'assistant vous souhaite la bienvenue sur l'écran d'accueil habillé aux couleurs Studio de Sersif Board. Cliquez sur « Next > » pour démarrer.",
      nextLabel: "Next >",
    },
    {
      title: "2. License Agreement (GPLv2)",
      desc: "Affiche la licence Open Source de Sersif Board. Cliquez sur « I Agree » pour accepter et passer à la sélection du mode d'installation.",
      nextLabel: "I Agree >",
    },
    {
      title: "3. Choose Install Mode & Components",
      desc: "Choisissez d'installer pour tous les utilisateurs ou votre session actuelle, puis sélectionnez les composants : Sersif Board Core, Raccourci Bureau et associations (.xopp, .xopt, .xoj).",
      nextLabel: "Next >",
    },
    {
      title: "4. Choose Install Location",
      desc: "Par défaut : C:\\Program Files\\Sersif Board. Toutes les bibliothèques graphiques GTK3 et le moteur PDF sont copiés automatiquement dans ce dossier.",
      nextLabel: "Install",
    },
    {
      title: "5. Installing & Finish",
      desc: "Une barre de progression indique la copie des fichiers et la création des raccourcis. Sur le dernier écran, laissez cochée l'option « Launch Sersif Board now » et cliquez sur « Finish ».",
      nextLabel: "Finish",
    },
  ];

  const SEARCH_INDEX = [
    {
      title: "Stable Intel EXE — Sersif Board v1.3.8+sersif",
      text: "Télécharger l'installeur Windows 64-bit hors-ligne SersifBoard-1.3.8-win64-setup.exe",
      route: "installation",
      os: "windows",
    },
    {
      title: "Assistant d'installation (Next → I Agree → Install → Finish)",
      text: "Étapes détaillées de l'assistant Sersif Board avec raccourci Bureau et fichiers .xopp",
      route: "guide",
    },
    {
      title: "Présentation de Sersif Board",
      text: "Tableau blanc interactif, écriture stylet, annotation et exportation PDF hors-ligne",
      route: "home",
    },
  ];

  const tabButtons = Array.from(document.querySelectorAll(".nav-tab[data-route]"));
  const panels = {
    home: document.getElementById("view-home"),
    installation: document.getElementById("view-installation"),
    guide: document.getElementById("view-guide"),
  };

  function setRoute(routeName) {
    const target = panels[routeName] ? routeName : "home";
    tabButtons.forEach((btn) => {
      const active = btn.dataset.route === target;
      btn.setAttribute("aria-selected", active ? "true" : "false");
    });
    Object.entries(panels).forEach(([key, panel]) => {
      if (panel) panel.hidden = key !== target;
    });
    if (window.location.hash !== `#${target}`) {
      history.replaceState(null, "", `#${target}`);
    }
    window.scrollTo({ top: 0, behavior: "smooth" });
  }

  tabButtons.forEach((btn) => {
    btn.addEventListener("click", () => setRoute(btn.dataset.route));
  });

  document.querySelectorAll("[data-route]").forEach((el) => {
    if (!el.classList.contains("nav-tab")) {
      el.addEventListener("click", (ev) => {
        ev.preventDefault();
        setRoute(el.dataset.route);
      });
    }
  });

  document.querySelectorAll("[data-go]").forEach((el) => {
    el.addEventListener("click", () => setRoute(el.dataset.go));
  });

  // OS selector (Choose Your OS -> Windows | Linux | MacOS)
  const osButtons = Array.from(document.querySelectorAll(".os-btn[data-os]"));
  const osPanels = {
    windows: document.getElementById("os-panel-windows"),
    linux: document.getElementById("os-panel-linux"),
    macos: document.getElementById("os-panel-macos"),
  };

  function selectOs(osName) {
    const target = osPanels[osName] ? osName : "windows";
    osButtons.forEach((btn) => {
      btn.setAttribute("aria-pressed", btn.dataset.os === target ? "true" : "false");
    });
    Object.entries(osPanels).forEach(([key, panel]) => {
      if (panel) panel.hidden = key !== target;
    });
  }

  osButtons.forEach((btn) => {
    btn.addEventListener("click", () => selectOs(btn.dataset.os));
  });

  document.querySelectorAll("[data-select-os]").forEach((btn) => {
    btn.addEventListener("click", () => selectOs(btn.dataset.selectOs));
  });

  // Download click feedback
  const feedbackBanner = document.getElementById("download-feedback");
  document.querySelectorAll("[data-download-trigger]").forEach((link) => {
    link.addEventListener("click", () => {
      if (feedbackBanner) {
        feedbackBanner.hidden = false;
      }
    });
  });

  // Metadata display
  const sizeBadge = document.getElementById("installer-size-badge");
  const metaSize = document.getElementById("meta-size");
  const metaSha = document.getElementById("meta-sha256");
  if (sizeBadge && INSTALLER_META.sizeLabel !== "__SIZE_LABEL__") {
    sizeBadge.textContent = INSTALLER_META.sizeLabel;
  }
  if (metaSize) metaSize.textContent = INSTALLER_META.sizeLabel;
  if (metaSha) metaSha.textContent = INSTALLER_META.sha256;

  // Interactive Setup Wizard Walkthrough
  let wizardIndex = 0;
  const wizardNav = document.getElementById("wizard-steps-nav");
  const wizardTitle = document.getElementById("wizard-step-title");
  const wizardDesc = document.getElementById("wizard-step-desc");
  const wizardPrev = document.getElementById("wizard-prev");
  const wizardNext = document.getElementById("wizard-next");

  function renderWizard() {
    if (!wizardNav || !wizardTitle || !wizardDesc || !wizardPrev || !wizardNext) return;
    wizardNav.innerHTML = "";
    WIZARD_STEPS.forEach((step, idx) => {
      const pill = document.createElement("button");
      pill.type = "button";
      pill.className = "wizard-step-pill";
      pill.textContent = `Étape ${idx + 1}`;
      if (idx === wizardIndex) pill.setAttribute("aria-current", "step");
      pill.addEventListener("click", () => {
        wizardIndex = idx;
        renderWizard();
      });
      wizardNav.appendChild(pill);
    });

    const current = WIZARD_STEPS[wizardIndex];
    wizardTitle.textContent = current.title;
    wizardDesc.textContent = current.desc;
    wizardPrev.disabled = wizardIndex === 0;
    wizardNext.textContent = current.nextLabel;
  }

  if (wizardPrev && wizardNext) {
    wizardPrev.addEventListener("click", () => {
      if (wizardIndex > 0) {
        wizardIndex -= 1;
        renderWizard();
      }
    });
    wizardNext.addEventListener("click", () => {
      if (wizardIndex < WIZARD_STEPS.length - 1) {
        wizardIndex += 1;
        renderWizard();
      } else {
        setRoute("installation");
      }
    });
  }
  renderWizard();

  // Search box
  const searchInput = document.getElementById("site-search");
  const searchResults = document.getElementById("search-results");
  if (searchInput && searchResults) {
    searchInput.addEventListener("input", () => {
      const q = searchInput.value.trim().toLowerCase();
      if (!q) {
        searchResults.hidden = true;
        searchResults.innerHTML = "";
        return;
      }
      const hits = SEARCH_INDEX.filter(
        (item) => item.title.toLowerCase().includes(q) || item.text.toLowerCase().includes(q)
      );
      searchResults.hidden = false;
      if (!hits.length) {
        searchResults.innerHTML = `<p>Aucun résultat pour « ${q.replace(/[<>&"]/g, "")} ».</p>`;
        return;
      }
      const list = document.createElement("div");
      list.style.display = "grid";
      list.style.gap = "0.5rem";
      hits.forEach((hit) => {
        const btn = document.createElement("button");
        btn.type = "button";
        btn.className = "btn-outline";
        btn.style.justifyContent = "flex-start";
        btn.style.textAlign = "left";
        btn.textContent = `${hit.title} — ${hit.text}`;
        btn.addEventListener("click", () => {
          setRoute(hit.route);
          if (hit.os) selectOs(hit.os);
          searchResults.hidden = true;
        });
        list.appendChild(btn);
      });
      searchResults.innerHTML = "";
      searchResults.appendChild(list);
    });
  }

  // Initial route from hash
  const initialHash = (window.location.hash || "#home").replace("#", "");
  setRoute(initialHash);
})();
