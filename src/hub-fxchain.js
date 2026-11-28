// D:\workspace\Fanan_web_hub\src\hub-fxchain.js
//
// The FX chain: the studio's fifth bottom panel (its button beside the Console's), sharing the
// bottom with the Editor, the Audio Editor and the Console. It shows the selected channel's whole
// chain in a row, as the sound goes: its MIDI FX first, then its inserts, each on a card with its
// own screen, made smaller to fit the panel's height. More than fit scroll sideways.
//
// A MIDI FX's controls are drawn here (as in its window). A plugin's screen is Sonify's (MainFxChain.cpp):
// lent from its window to a native window over its card, where it works as it does in its window.
// A plugin whose own window is open stays there (its card offers to bring it here); one whose
// screen can't be lent (a WCLAP's page, the generic controls, a native CLAP's) opens in its window.
//
// Sends fxChainInfo {channel}, fxChainPlace {channel, clip, cards} (or {hidden}) and fxChainHere
// {channel, slot}; Sonify sends fxChain {channel, frozen, items: [{slot, kind, width, height}]}.

(() => {
  "use strict";

  const { $, element } = Hub;
  const HEAD = 26;                    // a card's title bar
  const MIN_WIDTH = 150;              // the narrowest card
  const NOTE_WIDTH = 220;             // a card that only says where its screen is
  const POWER = '<svg viewBox="0 0 16 16"><path d="M7.25 1.5h1.5v6h-1.5z"/><path d="M4.2 3.6l1.06 1.06A4.25 4.25 0 1 0 10.74 4.66L11.8 3.6A5.75 5.75 0 1 1 4.2 3.6z"/></svg>';
  const WINDOW = '<svg viewBox="0 0 16 16"><rect x="2" y="3" width="12" height="10" rx="1.5" fill="none" stroke="currentColor" stroke-width="1.3"/><path d="M2 5.8h12" stroke="currentColor" stroke-width="1.3"/></svg>';

  const MINIMIZE = '<svg viewBox="0 0 16 16"><path d="M3 10.6h10v1.7H3z"/></svg>';
  const REMOVE = '<svg viewBox="0 0 16 16"><path d="M4.5 4.5l7 7M11.5 4.5l-7 7" stroke="currentColor" stroke-width="1.6"/></svg>';

  /** Takes a device out of the chain, as the Console's x does (Undo puts it back). */
  const removeOf = (channel, link) => () => {
    if (link.kind === "midi") Hub.send("midiFxRemove", { trackId: channel, fxId: link.id });
    else Hub.send("removeInsert", { trackId: channel, insertId: link.id });
  };
  let info = { channel: -1, frozen: false, items: new Map() };   // Sonify's answer: the plugins' screens

  // Minimized cards (their title and Show it here, the screen back in its window): kept on this computer.
  const FOLD_KEY = "sonify.fxchain.minimized";
  let folded = new Set();
  try { folded = new Set(JSON.parse(localStorage.getItem(FOLD_KEY) || "[]")); } catch (error) { folded = new Set(); }
  const foldKey = (link) => `${link.kind}:${link.id}`;

  function setFolded(link, on) {
    if (on) folded.add(foldKey(link)); else folded.delete(foldKey(link));
    try { localStorage.setItem(FOLD_KEY, JSON.stringify([...folded])); } catch (error) { /* this run only */ }
    render(true);
  }
  let shownKey = "";                  // the chain as last drawn
  let asked = -1;                     // the channel last asked about
  let placeDue = false, sentHidden = false, lentAny = false;
  let shownSent = null;               // the channel Sonify last heard the panel shows (-1: closed)
  let wasOpen = false, pullWindows = false;   // the panel shown since it opened; its channel's windows still to bring onto cards

  const section = () => $("fxchain");
  const row = () => $("fxchain-row");
  const isOpen = () => !document.body.classList.contains("hide-fxchain") && !document.body.classList.contains("page-mode");
  const channelNow = () => (Hub.state.inspectMain ? Hub.MAIN : Hub.state.selected || 0);

  /** The page's own windows over the panel: the plugins' screens step aside for them. */
  function overlayOpen() {
    const boxes = [...document.querySelectorAll(".modal"), $("start-page"), $("scan-page")];
    if (boxes.some((box) => box && !box.hidden) || document.querySelector(".popup-menu")) return true;
    // A window of the page's own (a MIDI FX's, a WCLAP's page) over the row.
    const area = row() ? row().getBoundingClientRect() : null;
    if (!area) return false;
    return [...document.querySelectorAll(".screen-window")].some((win) => {
      if (win.hidden || win.offsetParent === null) return false;
      const r = win.getBoundingClientRect();
      return r.right > area.left && r.left < area.right && r.bottom > area.top && r.top < area.bottom;
    });
  }

  /** The chain of a channel as the page knows it: [{ kind: "midi" | "insert", id, name, on }]. */
  function chainOf(channel) {
    const track = channel === Hub.MAIN ? null : Hub.trackById(channel);
    if (channel !== Hub.MAIN && !track) return [];
    const midi = track && track.kind === "instrument" ? (track.midiFx || []) : [];
    return [
      ...midi.map((device) => ({ kind: "midi", id: device.id, name: Hub.midiFx ? Hub.midiFx.shownName(device) : device.name, on: device.on !== false })),
      ...Hub.insertsOf(channel).map((insert) => ({ kind: "insert", id: insert.insertId, name: insert.name, on: !insert.bypass }))
    ];
  }

  function channelTitle(channel) {
    if (channel === Hub.MAIN) return "Main";
    const track = Hub.trackById(channel);
    return track ? track.name : "";
  }

  /** The room a card's screen has: the row's height less its padding and the card's title bar. */
  function screenHeight() {
    const r = row();
    return Math.max(40, r.clientHeight - 16 - HEAD - 2);
  }

  // ---------------------------------------------------------------- drawing
  function render(force = false) {
    const root = section();
    if (!root) return;
    const channel = channelNow();
    const chain = chainOf(channel);
    const key = `${channel}|${info.channel === channel ? [...info.items.values()].map((i) => `${i.slot}:${i.kind}:${i.width}x${i.height}`).join(",") : "?"}|`
              + chain.map((c) => `${c.kind}${c.id}:${c.on ? 1 : 0}:${folded.has(foldKey(c)) ? 1 : 0}:${c.name}`).join(",") + `|${info.frozen}|${screenHeight()}`;

    $("fxchain-title").textContent = channelTitle(channel) ? `FX chain · ${channelTitle(channel)}` : "FX chain";
    if (key === shownKey && !force) { schedulePlace(); return; }
    shownKey = key;

    const list = row();
    if (Hub.midiFx) Hub.midiFx.dropCards();
    list.replaceChildren();
    const empty = $("fxchain-empty");
    const frozen = info.channel === channel && info.frozen;
    empty.hidden = chain.length > 0 && !frozen;
    empty.textContent = !channelTitle(channel) ? "Select a track: its MIDI FX and its effects show here, in a row."
      : frozen ? "This track is frozen: its snowflake unfreezes it, then its plugins show here."
      : "No MIDI FX or effects on this channel. Add one from the Browser, or in the Console.";

    if (!frozen) {
      const room = screenHeight();
      chain.forEach((link, index) => list.appendChild(folded.has(foldKey(link)) ? minimizedCard(channel, link)
                                                      : link.kind === "midi" ? midiCard(channel, link, room) : insertCard(channel, link, room, index)));
    }
    schedulePlace();
  }

  /** A card: its title bar (ON/OFF, name, minimize when onFold, its window, x) and its screen's place. */
  function card(link, width, onPower, onWindow, windowTitle, onFold = null, onRemove = null) {
    const box = element("div", `fxc-card fxc-${link.kind}${link.on ? "" : " bypassed"}`);
    box.dataset.kind = link.kind;
    box.dataset.id = String(link.id);
    box.style.width = `${Math.round(width)}px`;

    const head = element("div", "fxc-head");
    const power = element("button", "fxc-power");
    power.type = "button";
    power.innerHTML = POWER;
    power.setAttribute("aria-pressed", String(link.on));
    power.title = link.on ? `Switch ${link.name} off` : `Switch ${link.name} on`;
    power.setAttribute("aria-label", power.title);
    power.addEventListener("click", () => onPower(power));

    const name = element("span", "fxc-name", link.name);
    name.title = link.name;
    const tag = element("span", "fxc-tag", link.kind === "midi" ? "MIDI FX" : "FX");

    const open = element("button", "fxc-window");
    open.type = "button";
    open.innerHTML = WINDOW;
    open.title = windowTitle;
    open.setAttribute("aria-label", windowTitle);
    open.addEventListener("click", onWindow);

    head.append(power, tag, name);
    if (onFold) {
      const fold = element("button", "fxc-fold");
      fold.type = "button";
      fold.innerHTML = MINIMIZE;
      fold.title = `Minimize ${link.name}: just its title here, Show it here brings it back`;
      fold.setAttribute("aria-label", `Minimize ${link.name}`);
      fold.addEventListener("click", onFold);
      head.appendChild(fold);
    }
    head.appendChild(open);
    if (onRemove) {
      const remove = element("button", "fxc-remove");
      remove.type = "button";
      remove.innerHTML = REMOVE;
      remove.title = `Remove ${link.name} from the chain (Undo puts it back)`;
      remove.setAttribute("aria-label", `Remove ${link.name}`);
      remove.addEventListener("click", onRemove);
      head.appendChild(remove);
    }
    const screen = element("div", "fxc-screen");
    box.append(head, screen);
    return { box, screen };
  }

  function midiCard(channel, link, room) {
    const view = Hub.midiFx ? Hub.midiFx.cardView(channel, link.id) : null;
    // Its controls as in its window, a little smaller when the panel's short (scrolled when they don't fit).
    const zoom = view ? Hub.clamp(room / view.height, 0.8, 1) : 1;
    const { box, screen } = card(link, view ? view.width * zoom + 2 : NOTE_WIDTH,
      (power) => Hub.midiFx.setPower(channel, link.id, power),
      () => Hub.midiFx.openDevice(channel, link.id), `Open ${link.name} in its window`, () => setFolded(link, true), removeOf(channel, link));
    screen.classList.add("fxc-page");
    if (view) {
      view.body.style.zoom = String(zoom);
      screen.appendChild(view.body);
    }
    return box;
  }

  function insertCard(channel, link, room, index) {
    const item = info.channel === channel ? info.items.get(link.id) : null;
    const kind = item ? item.kind : "wait";
    const lent = kind === "lent" && item.width > 0 && item.height > 0;
    const scale = lent ? Math.min(1, room / item.height) : 1;
    const width = lent ? Math.max(MIN_WIDTH, item.width * scale) + 2 : NOTE_WIDTH;

    const { box, screen } = card(link, width,
      (power) => {
        const bypass = power.getAttribute("aria-pressed") === "true";
        power.setAttribute("aria-pressed", String(!bypass));
        box.classList.toggle("bypassed", bypass);
        Hub.send("bypassInsert", { trackId: channel, insertId: link.id, bypass });
      },
      () => Hub.openScreen(channel, link.id), `Open ${link.name} in its own window`, lent ? () => setFolded(link, true) : null, removeOf(channel, link));

    box.dataset.slot = String(link.id);
    if (lent) {
      box.dataset.scale = String(scale);
      screen.classList.add("fxc-lent");
      // Its screen goes over this place (a native window); the place shows while it comes.
      screen.style.height = `${Math.round(item.height * scale)}px`;
      return box;
    }

    screen.classList.add("fxc-note");
    const text = kind === "window" ? `${link.name} is open in its own window.`
      : kind === "outside" ? `${link.name}'s screen opens in a window of its own.`
      : kind === "page" ? `${link.name} has no screen of its own here: its controls open in a window.`
      : "Opening its screen…";
    if (text) screen.appendChild(element("p", "muted small", text));
    if (kind === "window") {
      const here = element("button", "plain-button small", "Show it here");
      here.type = "button";
      here.title = "Closes its window: its screen shows on this card";
      here.addEventListener("click", () => Hub.send("fxChainHere", { channel, slot: link.id }));
      screen.appendChild(here);
    } else if (kind === "outside" || kind === "page") {
      const open = element("button", "plain-button small", "Open");
      open.type = "button";
      open.addEventListener("click", () => Hub.openScreen(channel, link.id));
      screen.appendChild(open);
    }
    return box;
  }

  /** A minimized card: its title bar, and Show it here to bring its screen back. */
  function minimizedCard(channel, link) {
    const { box, screen } = card(link, NOTE_WIDTH,
      (power) => {
        if (link.kind === "midi") { Hub.midiFx.setPower(channel, link.id, power); return; }
        const bypass = power.getAttribute("aria-pressed") === "true";
        power.setAttribute("aria-pressed", String(!bypass));
        box.classList.toggle("bypassed", bypass);
        Hub.send("bypassInsert", { trackId: channel, insertId: link.id, bypass });
      },
      () => (link.kind === "midi" ? Hub.midiFx.openDevice(channel, link.id) : Hub.openScreen(channel, link.id)),
      `Open ${link.name} in its own window`, null, removeOf(channel, link));
    box.classList.add("minimized");
    screen.classList.add("fxc-note");
    screen.appendChild(element("p", "muted small", `${link.name} is minimized.`));
    const here = element("button", "plain-button small", "Show it here");
    here.type = "button";
    here.title = "Its screen back on this card";
    here.addEventListener("click", () => setFolded(link, false));
    screen.appendChild(here);
    return box;
  }

  // ---------------------------------------------------------------- the plugins' screens (native)
  function schedulePlace() {
    if (placeDue) return;
    placeDue = true;
    requestAnimationFrame(() => { placeDue = false; place(); });
  }

  /** Where each lent screen goes, cut to the row's visible part; hidden while the page is over them. */
  function place() {
    const channel = channelNow();

    // Sonify hears which channel the panel shows: an effect put on it shows on its card, not in a window.
    const shownNow = isOpen() ? channel : -1;
    if (shownNow !== shownSent) { shownSent = shownNow; Hub.send("fxChainShown", { channel: shownNow }); }

    if (!isOpen()) {
      wasOpen = false;
      // The panel closed (another panel, or the studio left): every screen back in its window.
      if (lentAny) Hub.send("fxChainPlace", { channel, cards: [] });
      lentAny = false;
      sentHidden = false;
      return;
    }
    if (overlayOpen()) {
      if (!sentHidden && lentAny) Hub.send("fxChainPlace", { hidden: true });
      sentHidden = true;
      return;
    }
    sentHidden = false;

    const list = row();
    const r = list.getBoundingClientRect();
    const clip = { x: Math.round(r.left + list.clientLeft), y: Math.round(r.top + list.clientTop), width: list.clientWidth, height: list.clientHeight };
    const cards = [];
    for (const box of list.querySelectorAll(".fxc-card[data-scale]")) {
      const s = box.querySelector(".fxc-screen").getBoundingClientRect();
      cards.push({ slot: Number(box.dataset.slot), x: Math.round(s.left), y: Math.round(s.top), width: Math.round(s.width), height: Math.round(s.height),
                   scale: Number(box.dataset.scale) });
    }
    if (!cards.length && !lentAny) return;
    lentAny = cards.length > 0;
    Hub.send("fxChainPlace", { channel, clip, cards });
  }

  /** The chain changed (or the channel did): Sonify says how each plugin's screen can show. */
  function ask(force = false) {
    if (!isOpen()) return;
    const channel = channelNow();
    if (!force && asked === channel) { render(); return; }
    if (asked !== channel || !wasOpen) pullWindows = true;   // a channel shown afresh: its open windows come onto their cards
    wasOpen = true;
    asked = channel;
    if (info.channel !== channel) info = { channel: -1, frozen: false, items: new Map() };
    render();
    Hub.send("fxChainInfo", { channel });
  }

  Hub.on("fxChain", (data) => {
    if (!data || data.channel !== channelNow()) return;
    info = { channel: data.channel, frozen: Boolean(data.frozen), items: new Map((data.items || []).map((i) => [i.slot, i])) };

    // Showing a channel afresh: every effect's screen on its card, its window closed for it. A window
    // opened later (the card's own button) stays a window.
    if (pullWindows) {
      pullWindows = false;
      const open = (data.items || []).filter((i) => i.kind === "window");
      if (open.length) { for (const i of open) Hub.send("fxChainHere", { channel: data.channel, slot: i.slot }); return; }
    }
    render();
  });

  // ---------------------------------------------------------------- following the studio
  let chainKey = "";
  Hub.on("tracks", () => {
    if (!isOpen()) return;
    const channel = channelNow();
    // Plugins added, removed, replaced or moved: Sonify's answer asked again.
    const key = `${channel}|` + Hub.insertsOf(channel).map((i) => `${i.insertId}:${i.name}`).join(",")
              + `|${(Hub.trackById(channel) || {}).frozen ? 1 : 0}`;
    if (key !== chainKey) { chainKey = key; ask(true); }
    else render();
  });
  Hub.on("selection", () => ask());
  Hub.on("layout", () => { if (isOpen()) { shownKey = ""; ask(true); } else place(); });
  Hub.on("studio", () => { if (isOpen()) ask(true); else place(); });

  Hub.on("ready", () => {
    const list = row();
    if (!list) return;
    list.addEventListener("scroll", schedulePlace, { passive: true });
    // A plugin's own window closed meanwhile: coming back to the panel, its screen comes back to its card.
    section().addEventListener("pointerenter", () => {
      if (isOpen() && [...info.items.values()].some((item) => item.kind === "window")) Hub.send("fxChainInfo", { channel: channelNow() });
    });
    // A vertical wheel over the row scrolls it sideways (the cards' own controls keep theirs).
    list.addEventListener("wheel", (event) => {
      if (event.deltaY === 0 || event.target.closest(".fxc-page")) return;
      list.scrollLeft += event.deltaY;
      event.preventDefault();
    }, { passive: false });
    if (window.ResizeObserver) new ResizeObserver(() => { if (isOpen()) render(); }).observe(section());
    window.addEventListener("resize", schedulePlace);
    // The page's dialogs and menus (and its own windows) over the panel: the screens step aside.
    const watch = new MutationObserver(() => { if (isOpen() && lentAny) schedulePlace(); });
    for (const box of [...document.querySelectorAll(".modal"), $("start-page"), $("scan-page")])
      if (box) watch.observe(box, { attributes: true, attributeFilter: ["hidden"] });
    watch.observe(document.body, { childList: true });
    const screens = $("screens");
    if (screens) watch.observe(screens, { childList: true, subtree: true, attributes: true, attributeFilter: ["style", "hidden"] });
  });
})();
