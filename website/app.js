const GITHUB_REPO = "MeerTech0/Onyz-OS";
const RELEASES_API = `https://api.github.com/repos/${GITHUB_REPO}/releases/latest`;
const RELEASES_PAGE = `https://github.com/${GITHUB_REPO}/releases`;

// -------- Interactive Desktop Preview --------
const APP_VIEWS = {
  files: {
    title: "Onyz Files — Home",
    html: `
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:14px;">
        <strong style="font-size:13.5px;">Quick Access</strong>
        <span style="font-size:11px;opacity:.65;">Local · Encrypted (LUKS2)</span>
      </div>
      <div class="win-grid">
        <div class="win-card"><strong>Desktop</strong><span>4 items</span></div>
        <div class="win-card"><strong>Documents</strong><span>Word, Excel, PDF</span></div>
        <div class="win-card"><strong>Downloads</strong><span>Verified ISOs</span></div>
        <div class="win-card"><strong>Pictures</strong><span>Wallpapers &amp; RAW</span></div>
        <div class="win-card"><strong>Projects</strong><span>Onyz Studio</span></div>
        <div class="win-card"><strong>Snapshots</strong><span>Btrfs Restore Points</span></div>
      </div>
      <div style="margin-top:16px;padding:11px 13px;border-radius:10px;background:rgba(158,192,245,0.1);border:1px solid rgba(158,192,245,0.22);font-size:12px;">
        Tip: Right-click any file → <strong>Restore previous version</strong> powered by automatic Btrfs snapshots.
      </div>
    `
  },
  store: {
    title: "Onyz Store — Verified Apps",
    html: `
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:14px;">
        <strong style="font-size:13.5px;">Featured on Onyz OS</strong>
        <span style="font-size:11px;opacity:.65;">Native · Flatpak · Windows Bridge</span>
      </div>
      <div class="win-grid">
        <div class="win-card"><strong>Onyz Office</strong><span>DOCX · XLSX · PPTX</span></div>
        <div class="win-card"><strong>Steam &amp; Proton</strong><span>Gaming ready</span></div>
        <div class="win-card"><strong>Windows Mode</strong><span>Seamless Win11 apps</span></div>
        <div class="win-card"><strong>Onyz Remote</strong><span>RDP &amp; SSH in one</span></div>
        <div class="win-card"><strong>VS Code / Git</strong><span>Developer essentials</span></div>
        <div class="win-card"><strong>OBS Studio</strong><span>4K capture &amp; stream</span></div>
      </div>
    `
  },
  terminal: {
    title: "Onyz Terminal — zsh",
    html: `
      <div class="term-box">
        <div><span class="term-prompt">onyz@studio</span>:~$ cat /etc/os-release</div>
        <div>NAME="Onyz OS"</div>
        <div>PRETTY_NAME="Onyz OS (Debian 13 Trixie)"</div>
        <div>VERSION="1.0"</div>
        <div>ID=onyzos</div>
        <div>VENDOR="Onyz Studio"</div>
        <div>HOME_URL="https://github.com/MeerTech0/Onyz-OS"</div>
        <br>
        <div><span class="term-prompt">onyz@studio</span>:~$ onyz-status</div>
        <div>✓ AppArmor hardening: active</div>
        <div>✓ Telemetry services: 0 running</div>
        <div>✓ Btrfs snapshots: hourly &amp; pre-update</div>
        <div>✓ Windows Mode virtualization: ready</div>
      </div>
    `
  },
  taskman: {
    title: "Onyz Task Manager — Performance",
    html: `
      <div style="margin-bottom:16px;font-size:12px;opacity:.76;">
        Idle desktop footprint — Debian 13 + KDE Plasma, zero background ads or telemetry.
      </div>
      <div class="stat-row">
        <span>CPU Usage</span>
        <div class="stat-bar"><i style="width:14%"></i></div>
        <strong>1.4%</strong>
      </div>
      <div class="stat-row">
        <span>Memory (RAM)</span>
        <div class="stat-bar"><i style="width:22%"></i></div>
        <strong>1.1 GB</strong>
      </div>
      <div class="stat-row">
        <span>GPU Compositor</span>
        <div class="stat-bar"><i style="width:9%"></i></div>
        <strong>Wayland</strong>
      </div>
      <div class="stat-row">
        <span>Telemetry</span>
        <div class="stat-bar"><i style="width:0%"></i></div>
        <strong>0 KB/s</strong>
      </div>
    `
  }
};

const monitor = document.getElementById("monitorFrame");
const winTitle = document.getElementById("osWinTitle");
const winBody = document.getElementById("osWinBody");
const startMenu = document.getElementById("startMenu");
const themeDarkBtn = document.getElementById("themeDarkBtn");
const themeLightBtn = document.getElementById("themeLightBtn");

function openMockApp(appKey) {
  const view = APP_VIEWS[appKey];
  if (!view) return;
  winTitle.textContent = view.title;
  winBody.innerHTML = view.html;
  document.querySelectorAll(".tb-btn[data-app]").forEach((btn) => {
    btn.classList.toggle("active", btn.dataset.app === appKey);
  });
  document.querySelectorAll(".chip[data-app]").forEach((btn) => {
    btn.classList.toggle("active", btn.dataset.app === appKey);
  });
  startMenu?.classList.remove("open");
}

function setDesktopTheme(mode) {
  const isLight = mode === "light";
  monitor?.classList.toggle("is-light", isLight);
  themeDarkBtn?.classList.toggle("active", !isLight);
  themeLightBtn?.classList.toggle("active", isLight);
}

openMockApp("files");

document.querySelectorAll("[data-app]").forEach((el) => {
  el.addEventListener("click", () => openMockApp(el.dataset.app));
});

themeDarkBtn?.addEventListener("click", () => setDesktopTheme("dark"));
themeLightBtn?.addEventListener("click", () => setDesktopTheme("light"));

document.getElementById("startBtn")?.addEventListener("click", (e) => {
  e.stopPropagation();
  startMenu?.classList.toggle("open");
});

monitor?.addEventListener("click", (e) => {
  if (!e.target.closest("#startMenu") && !e.target.closest("#startBtn")) {
    startMenu?.classList.remove("open");
  }
});

// Clock in taskbar
function updateClock() {
  const now = new Date();
  const timeEl = document.getElementById("tbTime");
  const dateEl = document.getElementById("tbDate");
  if (timeEl) {
    timeEl.textContent = now.toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" });
  }
  if (dateEl) {
    dateEl.textContent = now.toLocaleDateString([], { month: "short", day: "numeric", year: "numeric" });
  }
}
updateClock();
setInterval(updateClock, 30000);

// -------- Copy buttons --------
document.querySelectorAll("[data-copy]").forEach((btn) => {
  btn.addEventListener("click", async () => {
    const targetId = btn.dataset.copy;
    const text = targetId ? document.getElementById(targetId)?.textContent?.trim() : btn.dataset.copyText;
    if (!text) return;
    try {
      await navigator.clipboard.writeText(text);
      const prev = btn.textContent;
      btn.textContent = "Copied!";
      setTimeout(() => { btn.textContent = prev; }, 1600);
    } catch {
      btn.textContent = "Select manually";
    }
  });
});

// -------- Reveal on scroll --------
const io = new IntersectionObserver(
  (entries) => {
    entries.forEach((entry) => {
      if (entry.isIntersecting) {
        entry.target.classList.add("visible");
        io.unobserve(entry.target);
      }
    });
  },
  { threshold: 0.12 }
);
document.querySelectorAll(".reveal").forEach((el) => io.observe(el));

// -------- Live GitHub Release / ISO Loader --------
function formatBytes(bytes) {
  if (!bytes) return "~2.3 GB";
  const gb = bytes / (1024 * 1024 * 1024);
  if (gb >= 1) return `${gb.toFixed(2)} GB`;
  return `${(bytes / (1024 * 1024)).toFixed(0)} MB`;
}

async function loadLatestRelease() {
  const statusEl = document.getElementById("dlStatus");
  const statusText = document.getElementById("dlStatusText");
  const titleEl = document.getElementById("dlTitle");
  const primaryBtn = document.getElementById("dlPrimaryBtn");
  const shaBtn = document.getElementById("dlShaBtn");
  const verEl = document.getElementById("dlVersion");
  const sizeEl = document.getElementById("dlSize");
  const dateEl = document.getElementById("dlDate");
  const heroBtn = document.getElementById("heroDlBtn");

  try {
    const res = await fetch(RELEASES_API, {
      headers: { Accept: "application/vnd.github+json" }
    });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const release = await res.json();
    const assets = Array.isArray(release.assets) ? release.assets : [];
    const iso = assets.find((a) => /\.iso$/i.test(a.name));
    const sha = assets.find((a) => /sha256/i.test(a.name));

    if (iso) {
      statusEl?.classList.add("ready");
      if (statusText) statusText.textContent = "Live ISO Ready for Download";
      if (titleEl) titleEl.textContent = release.name || `Onyz OS ${release.tag_name}`;
      if (primaryBtn) {
        primaryBtn.href = iso.browser_download_url;
        primaryBtn.innerHTML = `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 3v12m0 0l-4-4m4 4l4-4M4 17v2a2 2 0 002 2h12a2 2 0 002-2v-2"/></svg> Download ${iso.name}`;
      }
      if (heroBtn) {
        heroBtn.href = iso.browser_download_url;
      }
      if (sha && shaBtn) {
        shaBtn.href = sha.browser_download_url;
        shaBtn.style.display = "inline-flex";
      }
      if (verEl) verEl.textContent = release.tag_name;
      if (sizeEl) sizeEl.textContent = formatBytes(iso.size);
      if (dateEl && release.published_at) {
        dateEl.textContent = new Date(release.published_at).toLocaleDateString([], {
          year: "numeric",
          month: "short",
          day: "numeric"
        });
      }
      return;
    }

    // Release exists without attached ISO yet
    if (statusText) statusText.textContent = `Release ${release.tag_name} — ISO building via GitHub Actions`;
    if (primaryBtn) primaryBtn.href = release.html_url || RELEASES_PAGE;
  } catch {
    if (statusText) statusText.textContent = "Awaiting first GitHub Actions ISO release";
    if (primaryBtn) primaryBtn.href = RELEASES_PAGE;
  }
}

loadLatestRelease();
