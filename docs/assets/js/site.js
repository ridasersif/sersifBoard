(() => {
  const STORAGE_KEY = "color-scheme";
  const meta = document.querySelector('meta[name="color-scheme"]');
  const themeBtn = document.querySelector("[data-theme-toggle]");
  const darkQuery = window.matchMedia("(prefers-color-scheme: dark)");

  const getStoredScheme = () => {
    try {
      const value = localStorage.getItem(STORAGE_KEY);
      return value === "light" || value === "dark" ? value : null;
    } catch {
      return null;
    }
  };

  const applyScheme = (scheme) => {
    if (meta) {
      meta.content = scheme ?? "light dark";
    }
  };

  if (themeBtn) {
    themeBtn.addEventListener("click", () => {
      const stored = getStoredScheme();
      const systemScheme = darkQuery.matches ? "dark" : "light";
      const currentRendered = stored ?? systemScheme;
      const targetScheme = currentRendered === "dark" ? "light" : "dark";

      try {
        if (targetScheme === systemScheme) {
          localStorage.removeItem(STORAGE_KEY);
          applyScheme(null);
        } else {
          localStorage.setItem(STORAGE_KEY, targetScheme);
          applyScheme(targetScheme);
        }
      } catch {
        applyScheme(targetScheme);
      }
    });
  }

  window.addEventListener("storage", (event) => {
    if (event.key === STORAGE_KEY) {
      applyScheme(getStoredScheme());
    }
  });

  /* Responsive single-tree navigation (navbar guide) */
  const header = document.querySelector(".site-header");
  const inner = header?.querySelector(".header-inner");
  const menu = document.getElementById("site-menu");

  if (!header || !inner || !menu) {
    return;
  }

  let lastHeaderWidth = 0;

  const measureNav = () => {
    const wasOpen = menu.matches(":popover-open, .\\:popover-open");
    header.classList.add("is-measuring", "is-wide");
    menu.removeAttribute("popover");

    const fits = inner.scrollWidth <= inner.clientWidth;

    if (!fits) {
      header.classList.remove("is-wide");
      menu.setAttribute("popover", "auto");
      if (wasOpen && typeof menu.showPopover === "function") {
        try {
          menu.showPopover();
        } catch {
          // Ignore if already open or unsupported
        }
      }
    }

    lastHeaderWidth = header.clientWidth;
    requestAnimationFrame(() => {
      header.classList.remove("is-measuring");
    });
  };

  const ro = new ResizeObserver(() => {
    const isWide = header.classList.contains("is-wide");
    const width = header.clientWidth;
    if (isWide || width > lastHeaderWidth) {
      measureNav();
    } else {
      lastHeaderWidth = width;
    }
  });

  ro.observe(header);
  ro.observe(menu);
  measureNav();
})();
