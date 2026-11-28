// D:\workspace\Fanan_web_hub\src\hub-ai.js
//
// Fanan AI, the AI Assistant: ask in words, and it does it in the song (tracks, instruments,
// effect chains, sidechains, plugin settings, notes, tempo). Each request is one undo step (Ctrl+Z
// takes back everything it did). The conversation is in a window of its own over the studios: the
// transport's AI Assistant button (lower right) or View > AI Assistant opens and closes it; its bar
// drags it, its corner sizes it, and it opens again where it was left (kept on this computer). It
// stays out of the Plugins Creator Studio and the Web Browser, whose pages are Sonify's own windows
// (it comes back with the next studio), and closing it keeps the conversation.
//
// The flag, on the Send line: a request can be flagged with the studio it's about (Studio, Analog
// Board, Song Builder Blocks, Plugins Creator Studio, Live Show Studio, Sampling Studio, Web
// Browser), so Fanan AI
// takes it in that studio's terms. A choice, not a must: "No flag" leaves it to the AI. The flag
// stays until it's changed, and each flagged request shows its flag in the conversation. It works through Fanan's server with the Fanan
// account's credits (the same as Stella AI Studio's), so it needs the user signed in and
// the internet allowed.
//
// Answers show as Stella AI's do: short plain words, bold and italic as fonts, bullets as
// dots, and what the user should answer or do in yellow (==marked== by the AI, or any
// question when it marked none). The marks never show, and code never shows.
//
// Voice control (the row above the box, when Sonify offers it): the musician talks to Sonify
// from the recording room, into the mic on the chosen input: "Sonify", what they want, then
// "over". Sonify answers with beeps; what was said shows here, and requests for Fanan AI in
// the conversation, marked with a mic.
//
// Phone remote (the row under it, when Sonify offers it): Fanan AI from a phone, by text. In the
// studio, the phone scans the QR code (same Wi-Fi: Sonify serves the page itself); away, it opens
// the page /sonify of Fanan's site, signed in to the same account. Its requests show in the
// conversation like typed ones.

(() => {
  "use strict";

  const { $, element } = Hub;
  let state = { busy: false, stopping: false, entries: [], configured: true, blocked: false, status: "checking",
                signedIn: false, credits: -1, siteAvailable: false, deep: false, deepNow: false };
  let voice = { offered: false, enabled: false, why: "", stage: "off", heard: "", message: "", input: -1, inputs: [] };
  let remote = { offered: false, enabled: false, why: "", connected: false, problem: "", url: null, email: "",   // url: null until Sonify says
                 localUrl: "", localProblem: "", localSeen: false };
  let qrShown = "";   // the address the QR code was drawn for

  const EXAMPLES = [
    "Add a synth on a new track and write an 8-bar chord progression in A minor",
    "Put a compressor on the bass and sidechain it to the kick",
    "Make a reverb FX channel and send the keys to it",
  ];

  // ---------------------------------------------------------------- answers, as Stella AI shows them
  /** A line's inline marks, each only when it's closed on the same line: **bold**, *italic*,
      `code` (shown as plain words), and ==a question or a task for the user== (yellow). */
  function parseLine(line, bold) {
    const runs = [];
    let italic = false, code = false, ask = false;
    let current = { text: "", bold, italic, code, ask };

    const flush = () => {
      if (current.text) runs.push(current);
      current = { text: "", bold, italic, code, ask };
    };
    const closedLater = (mark, from) => line.indexOf(mark, from) >= 0;

    for (let i = 0; i < line.length;) {
      const rest = line.slice(i);
      if (!code && rest.startsWith("**") && (bold || closedLater("**", i + 2))) {
        flush(); bold = !bold; current.bold = bold; i += 2;
      } else if (!code && rest.startsWith("==") && (ask || closedLater("==", i + 2))) {
        flush(); ask = !ask; current.ask = ask; i += 2;
      } else if (line[i] === "`" && (code || closedLater("`", i + 1))) {
        flush(); code = !code; current.code = code; i += 1;
      } else if (!code && line[i] === "*" && (italic || (i + 1 < line.length && line[i + 1] !== " " && closedLater("*", i + 1)))) {
        flush(); italic = !italic; current.italic = italic; i += 1;
      } else {
        current.text += line[i]; i += 1;
      }
    }

    flush();
    return runs;
  }

  /** When an answer marks nothing for the user, its questions are found by their "?". */
  function markQuestions(line) {
    let result = "", sentence = "";
    for (let i = 0; i < line.length; i++) {
      sentence += line[i];
      const end = line[i] === "." || line[i] === "!" || line[i] === "?";
      if (end && (i + 1 === line.length || line[i + 1] === " ")) {
        const trimmed = sentence.trim();
        result += line[i] === "?" && trimmed ? sentence.slice(0, sentence.length - trimmed.length) + "==" + trimmed + "==" : sentence;
        sentence = "";
      }
    }
    return result + sentence;
  }

  function renderAnswer(text) {
    // A fenced block of code is left out, whatever the AI wrote.
    const lines = [];
    let inCode = false;
    for (const line of text.split(/\r?\n/)) {
      if (line.trimStart().startsWith("```")) inCode = !inCode;
      else if (!inCode) lines.push(line);
    }
    while (lines.length && !lines[lines.length - 1].trim()) lines.pop();

    const marked = text.includes("==");
    const box = element("div", "ai-text");

    for (const original of lines) {
      let line = original;
      const trimmed = line.trimStart();
      let kind = "";

      if (trimmed === "---" || trimmed === "***" || trimmed === "___") line = "";
      else if (trimmed.startsWith("#")) { line = trimmed.replace(/^#+\s*/, ""); kind = " heading"; }
      else if (/^([-*]|\u2022) /.test(trimmed)) { line = trimmed.slice(2); kind = " bullet"; }
      else if (trimmed.startsWith("> ")) line = trimmed.slice(2);

      if (!marked) line = markQuestions(line);

      const row = element("div", "ai-line" + kind);
      row.dir = "auto";   // Hebrew, Arabic...: right to left
      for (const run of parseLine(line, kind === " heading")) {
        const span = element("span", [run.bold && "ai-bold", run.italic && "ai-italic", run.ask && "ai-ask"].filter(Boolean).join(" "), run.text);
        row.appendChild(span);
      }
      box.appendChild(row);
    }

    return box;
  }

  // ---------------------------------------------------------------- the conversation
  function render() {
    const log = $("ai-log");
    const nearBottom = log.scrollHeight - log.scrollTop - log.clientHeight < 40;
    log.replaceChildren();

    if (!state.entries.length) {
      const hello = element("div", "ai-hello");
      hello.appendChild(element("p", "", "Tell Fanan AI what you want in your song, and it does it while you listen. Undo takes back everything it did."));
      for (const text of EXAMPLES) {
        const example = element("button", "ai-example", text);
        example.type = "button";
        example.addEventListener("click", () => { $("ai-input").value = text; $("ai-input").focus(); });
        hello.appendChild(example);
      }
      log.appendChild(hello);
    }

    for (const entry of state.entries) {
      if (entry.role === "user" || entry.role === "notice") {
        if (entry.role === "user" && entry.studio) log.appendChild(flagChip(entry.studio));
        const line = element("div", entry.role === "user" ? "ai-user" : "ai-error", entry.text);
        line.dir = "auto";
        if (entry.spoken) {
          line.classList.add("spoken");
          line.title = "Said into the mic";
          line.prepend(micIcon());
        }
        log.appendChild(line);
        continue;
      }

      const steps = entry.steps || [];
      if (!steps.length && !entry.text) continue;   // nothing to show yet

      const box = element("div", "ai-assistant");
      if (steps.length) {
        const list = element("ul", "ai-steps");
        for (const step of steps) {
          const item = element("li", "ai-step" + (step.ok ? "" : " failed"));
          item.append(element("span", "ai-step-mark", step.ok ? "\u2713" : "\u2715"), element("span", "", step.text));
          list.appendChild(item);
        }
        box.appendChild(list);
      }
      if (entry.text) box.appendChild(renderAnswer(entry.text));
      log.appendChild(box);
    }

    if (localNote) {
      const note = element("div", "ai-local-note", localNote);
      note.dir = "auto";
      log.appendChild(note);
    }
    if (state.busy) log.appendChild(element("div", "ai-working", state.stopping ? "Stopping after this step\u2026" : "Fanan AI is working\u2026"));
    if (nearBottom || state.busy) log.scrollTop = log.scrollHeight;

    // Why it can't work right now, if it can't, and what to do about it.
    const [reason, action, actionText] = whyNot();
    $("ai-notice").hidden = !reason;
    $("ai-notice-text").textContent = reason;
    $("ai-notice-action").hidden = !action;
    $("ai-notice-action").textContent = actionText || "";
    $("ai-notice-action").onclick = action;
    $("ai-input").disabled = Boolean(reason);
    $("ai-send").disabled = Boolean(reason);
    $("ai-send").hidden = state.busy;
    $("ai-stop").hidden = !state.busy;
    $("ai-stop").disabled = state.stopping;
    $("ai-clear").disabled = state.busy || !state.entries.length;
    renderDeep();
    renderBrain();
    renderExtras();

    // The account's credits, with a way to get more.
    const credits = $("ai-credits");
    credits.replaceChildren();
    if (notFanan()) {
      // Who answers instead of the credits (no credits are used).
      const who = element("button", "ai-buy", brain().label || "");
      who.type = "button";
      who.title = "Who answers: press to change it";
      who.addEventListener("click", () => openBrain(true));
      credits.appendChild(who);
    } else if (state.signedIn && state.credits >= 0) {
      credits.appendChild(document.createTextNode(`${state.credits} ${state.credits === 1 ? "credit" : "credits"}`));
      if (state.siteAvailable) {
        const buy = element("button", "ai-buy", "Buy credits");
        buy.type = "button";
        buy.title = "Buy Fanan AI credits on the Fanan site: they work in every Fanan app";
        buy.addEventListener("click", () => Hub.run("buyCredits"));
        credits.append(" · ", buy);
      }
    }
  }

  /** [why Fanan AI can't work right now, what a button does about it, the button's text]. */
  function whyNot() {
    // A local model or the user's own key: only what that one needs (no account, no credits).
    if (notFanan()) return brain().why ? [brain().why, () => openBrain(true), "AI settings"] : [""];
    const tryAgain = () => Hub.send("accountCheck");
    if (!state.configured) return ["Fanan AI isn't set up in this build yet."];
    if (state.blocked) return ["The internet is blocked (top left): Fanan AI works through it."];
    if (state.status === "checking") return ["Connecting to Fanan's server…"];
    if (state.status === "noInternet") return ["No internet connection: Fanan AI works through it.", tryAgain, "Try again"];
    if (state.status !== "online") return ["Fanan's server isn't responding right now.", tryAgain, "Try again"];
    if (!state.signedIn) return ["Sign in to use Fanan AI. It's your Fanan account: its Fanan AI credits work in every Fanan app.", () => Hub.run("account"), "Sign in"];
    if (state.credits === 0) return ["You're out of credits.", () => Hub.run("buyCredits"), "Buy credits"];
    return [""];
  }

  /** What the user has picked on the page, for Fanan AI's get_song ("selection"): song positions
      in quarter notes (the native side turns them into bars). */
  function selection() {
    const out = {};
    const clips = Hub.state.selectedClips || [];
    if (clips.length) {
      out.clips = [];
      for (const track of Hub.state.tracks || [])
        for (const clip of track.clips || [])
          if (clips.includes(clip.id)) out.clips.push({ trackId: track.id, clipId: clip.id, start: clip.start, length: clip.length });
    }
    const range = Hub.arrange && Hub.arrange.rangeSelection ? Hub.arrange.rangeSelection() : null;
    if (range) out.range = { from: range.from, to: range.to, trackIds: range.trackIds };
    const ed = Hub.editor;
    if (ed && ed.isOpen()) {
      const s = ed.state;
      const picked = s.notes.filter((n) => n.selected);
      out.editor = { trackId: s.trackId, clipId: s.clipId,
                     notes: picked.slice(0, 256).map((n) => ({ pitch: n.pitch, start: n.start, length: n.length, velocity: n.velocity })),
                     selectedCount: picked.length };
      if (s.range) out.editor.range = { from: s.range.from, to: s.range.to };
    }
    return out;
  }

  function send() {
    let text = $("ai-input").value.trim();
    if (!text || $("ai-input").disabled) return;
    if (text.startsWith("/") && text.length > 1) {
      const local = !["/mixcheck", "/chords", "/versions", "/sounds", "/plan"].includes(text.split(/\s+/)[0].toLowerCase())
                    && SLASH.some(([c]) => c === text.split(/\s+/)[0].toLowerCase());
      if (state.busy && !local) return;
      const expanded = slashCommand(text);
      $("ai-input").value = "";
      renderSlash();
      if (!expanded) return;
      text = expanded;
    }
    if (state.busy) return;
    localNote = "";
    const studio = $("ai-flag").value;
    Hub.send("aiSend", studio ? { text, studio, selection: selection() } : { text, selection: selection() });
    $("ai-input").value = "";
  }

  // ---------------------------------------------------------------- Deep
  /** Deep: every request to Fanan AI's strongest model. Off, the quick one takes it, and a long
      request (one that has taken many steps) finishes deep by itself: the button says so while
      it does. */
  function renderDeep() {
    const button = $("ai-deep");
    const stepped = Boolean(state.deepNow) && !state.deep;
    button.hidden = brain().kind === "local";   // one model there: nothing deeper to go to
    button.classList.toggle("on", Boolean(state.deep));
    button.classList.toggle("stepped", stepped);
    button.setAttribute("aria-pressed", state.deep ? "true" : "false");
    button.title = state.deep
      ? "Deep is on: every request goes to Fanan AI's strongest model (it costs twice the credits). Press to turn it off."
      : stepped
        ? "This request got long, so Fanan AI went deep by itself to finish it. Press to keep every request deep."
        : "Deep: every request to Fanan AI's strongest model, for big jobs (twice the credits). Off, the quick model takes it and a long request finishes deep by itself.";
  }

  // ---------------------------------------------------------------- who answers (AiBrain)
  /** Fanan AI, a local model on this computer (Ollama, LM Studio...), or the user's own Anthropic
      key. The same assistant whichever: only each step's call to the model goes elsewhere. The
      settings are kept by Sonify, the key on this computer only (the page is told its last four). */
  let brainOpen = false;
  let brainModels = [];          // the local server's models, as it last said
  let brainResult = "";          // the Test's (or a failure's) line

  const brain = () => state.brain || { kind: "fanan" };
  const notFanan = () => brain().kind !== "fanan";

  function openBrain(open = !brainOpen) {
    brainOpen = open;
    renderBrain();
    if (brainOpen && brain().kind === "local" && !brainModels.length) Hub.send("aiBrain", { action: "models" });
  }

  function renderBrain() {
    const b = brain();
    $("ai-brain").hidden = !brainOpen;
    $("ai-brain-button").classList.toggle("on", brainOpen || notFanan());
    $("ai-brain-button").setAttribute("aria-expanded", brainOpen ? "true" : "false");
    for (const radio of document.querySelectorAll('input[name="ai-brain-kind"]')) {
      radio.checked = radio.value === b.kind;
      radio.disabled = Boolean(state.busy);
    }
    $("ai-brain-local").hidden = b.kind !== "local";
    $("ai-brain-key").hidden = b.kind !== "ownKey";
    $("ai-brain-test").hidden = b.kind === "fanan";

    $("ai-brain-server").value = b.localServer || "ollama";
    const url = $("ai-brain-url");
    if (document.activeElement !== url) url.value = b.localUrl || "";
    url.placeholder = b.localUrlShown || "";
    $("ai-brain-context-row").hidden = b.localServer === "openai";   // LM Studio sets it in its own window
    $("ai-brain-context").value = String(b.localContext || 32768);

    const models = $("ai-brain-model");
    const names = [...brainModels];
    if (b.localModel && !names.includes(b.localModel)) names.unshift(b.localModel);
    models.replaceChildren();
    if (!names.length) models.appendChild(new Option("Press Refresh to list the models", ""));
    else if (!b.localModel) models.appendChild(new Option("Choose a model", ""));
    for (const name of names) models.appendChild(new Option(name, name));
    models.value = b.localModel || "";

    $("ai-brain-keyhint").textContent = b.hasKey ? `A key is saved${b.keyHint ? ` (it ends in ${b.keyHint})` : ""}.` : "No key saved yet.";
    $("ai-brain-removekey").hidden = !b.hasKey;
    $("ai-brain-result").textContent = brainResult;

    // Who answers, on the window's bar.
    const sub = $("ai-window").querySelector(".aia-sub");
    if (sub) sub.textContent = b.label || "Fanan AI";
  }

  Hub.on("aiBrainReply", (data) => {
    if (data.kind === "models") {
      brainModels = (data.answer && data.answer.models) || [];
      brainResult = data.ok ? (brainModels.length ? "" : "The server has no models yet: download one there first (in Ollama: ollama pull qwen3:30b).") : data.message;
    } else if (data.kind === "test") {
      const a = data.answer || {};
      brainResult = data.ok
        ? `It answered in ${Number(a.seconds || 0).toFixed(1)} s${a.model ? ` (${a.model})` : ""}: ${(a.reply || "").trim().slice(0, 60) || "(no words)"}`
        : data.message;
    } else if (!data.ok) {
      brainResult = data.message;
    }
    renderBrain();
  });

  // ---------------------------------------------------------------- the flag
  const FLAG_ICON = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M3.5 14.5V2M3.5 2.5h8.2l-1.8 3 1.8 3H3.5" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linejoin="round" stroke-linecap="round"/></svg>';

  /** A studio's colour, as its tab in the top bar has it. */
  function flagColour(studio) {
    const option = [...$("ai-flag").options].find((o) => o.value === studio);
    return option && option.dataset.colour ? option.dataset.colour : "";
  }

  /** The flag over a request in the conversation. */
  function flagChip(studio) {
    const chip = element("div", "ai-flag-chip");
    chip.insertAdjacentHTML("afterbegin", FLAG_ICON);
    chip.appendChild(element("span", "", studio));
    const colour = flagColour(studio);
    if (colour) chip.style.setProperty("--flag", colour);
    chip.title = `Flagged: about the ${studio}`;
    return chip;
  }

  function renderFlag() {
    const studio = $("ai-flag").value;
    const box = $("ai-flag-box");
    box.classList.toggle("on", Boolean(studio));
    const colour = flagColour(studio);
    if (colour) box.style.setProperty("--flag", colour);
    else box.style.removeProperty("--flag");
    box.title = studio ? `Flagged: the request is about the ${studio}. Choose "No flag" to take it off.`
                       : "Flag the request with the studio it's about, so Fanan AI takes it in that studio's terms (a choice, not a must)";
  }

  // ---------------------------------------------------------------- voice control
  function micIcon() {
    const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
    svg.setAttribute("viewBox", "0 0 16 16");
    svg.setAttribute("class", "ai-mic");
    svg.setAttribute("aria-hidden", "true");
    svg.innerHTML = '<rect x="5.5" y="1.5" width="5" height="8.5" rx="2.5" fill="none" stroke="currentColor" stroke-width="1.4"/>'
                  + '<path d="M3.5 7.5a4.5 4.5 0 009 0M8 12v2.5" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linecap="round"/>';
    return svg;
  }

  function renderVoice() {
    $("ai-voice").hidden = !voice.offered;

    const toggle = $("voice-toggle");
    toggle.setAttribute("aria-checked", voice.enabled ? "true" : "false");
    toggle.classList.toggle("on", voice.enabled);
    toggle.classList.toggle("live", voice.enabled && voice.stage !== "off");

    // The song's inputs: the one the musician's mic is on.
    const select = $("voice-input");
    const names = ["Choose the mic's input…", ...voice.inputs];
    if (select.options.length !== names.length || names.some((name, i) => select.options[i].textContent !== name)) {
      select.replaceChildren(...names.map((name, i) => {
        const option = element("option", "", name);
        option.value = String(i - 1);
        return option;
      }));
    }
    select.value = String(voice.input >= 0 && voice.input < voice.inputs.length ? voice.input : -1);

    // What it's doing, or why it can't.
    let text, kind = "";
    if (!voice.enabled) text = "Talk to Sonify from the recording room: say “Sonify”, what you want, then “over”. It answers with beeps. What this mic hears goes to Fanan's server to be understood.";
    else if (voice.why) { text = voice.why; kind = " warn"; }
    else if (voice.stage === "command") { text = voice.heard ? `“${voice.heard}”… then say “over”.` : "Go on, then say “over”."; kind = " command"; }
    else text = "Listening for “Sonify”…";

    const status = $("voice-status");
    status.textContent = text;
    status.className = "voice-status" + kind;

    // The last command, or what went wrong.
    const last = $("voice-last");
    const showing = voice.enabled && !voice.why && voice.stage === "listening";
    last.textContent = !showing ? "" : voice.message ? voice.message : voice.heard ? `Last: “${voice.heard}”` : "";
    last.className = "voice-last" + (showing && voice.message ? " problem" : "");
  }

  // ---------------------------------------------------------------- phone remote
  function drawQr(text) {
    if (text === qrShown) return;
    qrShown = text;

    const box = $("remote-qr");
    box.replaceChildren();
    if (!text || typeof qrcode !== "function") return;

    const code = qrcode(0, "M");
    code.addData(text);
    code.make();

    // As an SVG of squares (the library's own markup isn't used: it's built here, safely).
    const count = code.getModuleCount();
    const ns = "http://www.w3.org/2000/svg";
    const svg = document.createElementNS(ns, "svg");
    svg.setAttribute("viewBox", `0 0 ${count} ${count}`);
    svg.setAttribute("shape-rendering", "crispEdges");
    let d = "";
    for (let row = 0; row < count; row++)
      for (let col = 0; col < count; col++)
        if (code.isDark(row, col)) d += `M${col} ${row}h1v1h-1z`;
    const path = document.createElementNS(ns, "path");
    path.setAttribute("d", d);
    path.setAttribute("fill", "#000");
    svg.append(path);
    box.append(svg);
  }

  function renderRemote() {
    $("ai-remote").hidden = !remote.offered;

    const toggle = $("remote-toggle");
    toggle.setAttribute("aria-checked", remote.enabled ? "true" : "false");
    toggle.classList.toggle("on", remote.enabled);
    toggle.classList.toggle("live", remote.enabled && (remote.connected || remote.localSeen));

    // In the studio: the QR code, while Sonify serves the page on this network.
    const localShown = remote.enabled && (Boolean(remote.localUrl) || Boolean(remote.localProblem));
    $("remote-local").hidden = !localShown;
    $("remote-away-title").hidden = !remote.enabled;
    drawQr(remote.enabled ? remote.localUrl : "");
    $("remote-qr").hidden = !remote.localUrl;
    $("remote-new-key").hidden = !remote.localUrl;

    const local = $("remote-local-status");
    local.textContent = remote.localProblem ? remote.localProblem
                      : remote.localSeen ? "A phone is connected."
                      : "Scan this with the phone's camera (the phone on this computer's Wi-Fi).";
    local.className = "voice-status" + (remote.localProblem ? " warn" : remote.localSeen ? " command" : "");

    // Away: the page's address on Fanan's site.
    const url = element("span", "remote-url", remote.url);
    const status = $("remote-status");
    let kind = "";
    status.replaceChildren();

    if (remote.url === null) {
      // Not heard from Sonify yet.
    } else if (!remote.enabled) {
      status.append("Talk to Fanan AI from your phone by text: in the studio by scanning a QR code, away on ",
                    remote.url ? url : "Fanan's site", ". Turn this on to start.");
    } else if (!remote.url) {
      status.append("Away from the studio, Sonify Remote isn't set up in this build yet.");
    } else if (remote.why) {
      status.append(remote.why);
      kind = " warn";
    } else if (remote.connected) {
      status.append("On your phone, open ", url, remote.email ? ` signed in as ${remote.email}.` : ".");
      kind = " command";
    } else if (remote.problem) {
      status.append(remote.problem);
      kind = " warn";
    } else {
      status.append("Connecting\u2026");
    }

    status.className = "voice-status" + kind;
  }

  Hub.on("aiState", (data) => {
    state = { ...state, ...data };
    render();
  });

  // Fanan AI drives Sonify as its screen does: a command (a menu's or key's action), or an event
  // sent exactly as the page sends it.
  Hub.on("aiRun", (data) => {
    if (data.command) {
      const run = Hub.commands[data.command];
      if (typeof run === "function") run();
    } else if (data.event) {
      Hub.send(data.event, data.payload || {});
    }
  });

  // ---------------------------------------------------------------- what only the page can do
  // Fanan AI's tools that run here (AiToolsMore.cpp): Magenta's models and the built-in MIDI
  // tools on a clip, and Show me's look at the screen and its pointer. Each answers aiPageReply.
  function settingValue(param, given) {
    if (param.choices && typeof given === "string") {
      const at = param.choices.findIndex((c) => String(c).toLowerCase() === given.toLowerCase());
      if (at >= 0) return at;
    }
    if (typeof given === "boolean") return given ? 1 : 0;
    const value = Number(given);
    return Number.isFinite(value) ? Hub.clamp(value, param.min, param.max) : param.value;
  }

  function generatorList() {
    const api = Hub.midiGenerators;
    if (!api) return { error: "The MIDI generators aren't here yet." };
    const list = api.list();
    const settingsOf = (key) => (api.params(key) || []).map((p) => ({ id: p.id, name: p.name, min: p.min, max: p.max,
                                                                    ...(p.choices ? { choices: p.choices } : {}), default: p.value }));
    return {
      magenta_on_this_build: Boolean(list.magentaBuilt),
      magenta: list.magenta.map((t) => ({ key: t.key, name: t.name, about: t.description, installed: t.installed, drums: t.drums,
                                          does: t.actions, ...(t.installed ? { settings: settingsOf(t.key) } : {}) })),
      builtin: list.builtin.map((t) => ({ key: t.key, name: t.name }))
    };
  }

  async function runGenerator(args) {
    const api = Hub.midiGenerators;
    if (!api) return { error: "The MIDI generators aren't here yet." };
    const find = (trackId, clipId) => {
      const track = Hub.trackById(Number(trackId));
      const clip = track && (track.clips || []).find((c) => c.id === Number(clipId));
      return track && clip ? { track, clip } : null;
    };
    const first = find(args.track_id, args.clip_id);
    if (!first) return { error: `There's no clip ${args.clip_id} on track ${args.track_id}.` };
    const key = String(args.key || "");
    const entry = api.list().magenta.find((t) => t.key === key);
    if (entry && !entry.installed) return { error: `${entry.name} isn't installed: the user installs it in the Browser's MIDI tab (a download, no credits).` };

    // Settings by id or name, the action by its name too; then the settings that depend on it.
    const values = {};
    const given = args.settings || {};
    for (let round = 0; round < 2; round++)
      for (const param of api.params(key, values) || []) {
        const match = Object.keys(given).find((k) => k.toLowerCase() === param.id.toLowerCase() || k.toLowerCase() === String(param.name).toLowerCase()
                                                     || (param.id === "action" && k.toLowerCase() === "do"));
        values[param.id] = match !== undefined ? settingValue(param, given[match]) : (values[param.id] !== undefined ? values[param.id] : param.value);
      }
    const choice = api.choice(key, values);
    if (!choice) return { error: `There's no MIDI generator ${key}: midi_generators lists them.` };
    const clips = [first];
    if (choice.tool && choice.action === "morph") {
      const other = find(args.other_track_id !== undefined ? args.other_track_id : args.track_id, args.other_clip_id);
      if (!other) return { error: "Blending goes from one clip to another: give other_clip_id (and other_track_id when it's on another track)." };
      clips.push(other);
    }
    const result = (await api.apply(clips, choice)) || {};
    return { ok: true, label: result.label || "The generator", new_track: Boolean(result.newTrack), changed: result.changed !== false };
  }

  function visible(el) {
    if (!el.isConnected || el.closest("[hidden]") || el.closest("#ai-window")) return false;
    const r = el.getBoundingClientRect();
    return r.width > 2 && r.height > 2 && r.bottom > 0 && r.right > 0 && r.top < innerHeight && r.left < innerWidth
      && getComputedStyle(el).visibility !== "hidden";
  }

  let partCount = 0;
  function screenParts(args) {
    const words = String(args.filter || "").toLowerCase().split(/\s+/).filter(Boolean);
    const parts = [];
    for (const el of document.querySelectorAll("button, [role=tab], [role=menuitem], select, input, a[href], [data-command], .menu-title, .t-button")) {
      if (!visible(el)) continue;
      const label = (el.getAttribute("aria-label") || el.title || el.textContent || el.placeholder || el.value || "").replace(/\s+/g, " ").trim().slice(0, 70);
      if (!label) continue;
      if (words.length && !words.every((w) => label.toLowerCase().includes(w))) continue;
      if (!el.id && !el.dataset.aiPart) el.dataset.aiPart = `part${++partCount}`;
      parts.push({ id: el.id || el.dataset.aiPart, label, kind: el.tagName.toLowerCase() === "select" ? "list" : el.tagName.toLowerCase() === "input" ? "field" : "button" });
      if (parts.length >= 140) break;
    }
    return { parts, note: parts.length >= 140 ? "Only the first 140: give filter words for the rest." : "" };
  }

  let pointer = null;
  function pointAt(args) {
    const id = String(args.id || "");
    const el = document.getElementById(id) || document.querySelector(`[data-ai-part="${CSS.escape(id)}"]`);
    if (!el || !visible(el)) return { error: "That part isn't on the screen now: call screen_parts again." };
    if (pointer) pointer.remove();
    el.scrollIntoView({ block: "nearest", inline: "nearest" });
    const r = el.getBoundingClientRect();
    pointer = element("div", "ai-pointer");
    const ring = element("div", "ai-pointer-ring");
    Object.assign(ring.style, { left: `${r.left - 6}px`, top: `${r.top - 6}px`, width: `${r.width + 12}px`, height: `${r.height + 12}px` });
    const note = element("div", "ai-pointer-note", String(args.text || "").slice(0, 300));
    note.dir = "auto";
    const below = r.bottom + 90 < innerHeight;
    Object.assign(note.style, { left: `${Hub.clamp(r.left, 8, innerWidth - 288)}px`, top: below ? `${r.bottom + 12}px` : `${Math.max(8, r.top - 12)}px` });
    if (!below) note.classList.add("above");
    pointer.append(ring, note);
    document.body.appendChild(pointer);
    const gone = () => { if (pointer) { pointer.remove(); pointer = null; } document.removeEventListener("pointerdown", gone, true); };
    setTimeout(() => document.addEventListener("pointerdown", gone, true), 0);
    setTimeout(gone, 20000);
    return { ok: true };
  }

  Hub.on("aiPageCall", async (request) => {
    let result;
    try {
      const args = request.args || {};
      if (request.call === "midi_generators") result = generatorList();
      else if (request.call === "run_midi_generator") result = await runGenerator(args);
      else if (request.call === "screen_parts") result = screenParts(args);
      else if (request.call === "point_at") result = pointAt(args);
      else result = { error: `The page can't do ${request.call}.` };
    } catch (error) {
      result = { error: error && error.message ? error.message : String(error) };
    }
    Hub.send("aiPageReply", { id: request.id, result });
  });

  // ---------------------------------------------------------------- the plan, versions, memory
  function renderExtras() {
    // The plan of a long request, ticked off as it goes.
    const plan = $("ai-plan");
    plan.replaceChildren();
    const p = state.plan;
    plan.hidden = !(p && p.steps && p.steps.length);
    if (!plan.hidden) {
      plan.appendChild(element("div", "ai-plan-title", p.title || "The plan"));
      const list = element("ol", "ai-plan-steps");
      for (const step of p.steps) list.appendChild(element("li", step.done ? "done" : "", step.text));
      plan.appendChild(list);
    }

    // Versions of a part: the user hears each with a click (one undo step).
    const bar = $("ai-versions");
    bar.replaceChildren();
    const sets = state.versions || [];
    bar.hidden = !sets.length;
    for (const set of sets) {
      const row = element("div", "ai-version-row");
      row.appendChild(element("span", "ai-version-name", set.name));
      set.labels.forEach((label, index) => {
        const b = element("button", "plain-button small" + (index === set.picked ? " primary" : ""), `${index + 1}. ${label}`);
        b.type = "button";
        b.title = "Hear this version (Undo goes back)";
        b.addEventListener("click", () => Hub.send("aiExtras", { action: "pickVersion", setId: set.id, index }));
        row.appendChild(b);
      });
      bar.appendChild(row);
    }

    // Sonify for other AI apps (MCP).
    const mcp = state.mcp || {};
    $("ai-mcp-on").checked = Boolean(mcp.on);
    $("ai-mcp-details").hidden = !mcp.on;
    $("ai-mcp-url").value = mcp.url || "";
    $("ai-mcp-token").value = mcp.token || "";
    $("ai-mcp-status").textContent = mcp.problem ? `It couldn't start: ${mcp.problem}`
      : !mcp.running ? "" : mcp.client ? `${mcp.client} is connected. Calls so far: ${mcp.calls || 0}. Each is one undo step.`
      : "Waiting for an app. Give it the address and the token (Copy setup), as an MCP server over HTTP.";

    $("ai-tutor").setAttribute("aria-pressed", state.tutor ? "true" : "false");
    $("ai-tutor").classList.toggle("on", Boolean(state.tutor));
    $("ai-memory-button").classList.toggle("on", Boolean(state.memory));
    if (memoryOpen && document.activeElement !== $("ai-memory-text")) $("ai-memory-text").value = state.memory || "";
  }

  let memoryOpen = false;
  function openMemory(open = !memoryOpen) {
    memoryOpen = open;
    $("ai-memory").hidden = !open;
    $("ai-memory-button").setAttribute("aria-expanded", open ? "true" : "false");
    if (open) { $("ai-memory-text").value = state.memory || ""; $("ai-memory-text").focus(); }
  }

  // ---------------------------------------------------------------- slash commands
  const SLASH = [
    ["/mixcheck", "Measure the mix, find the biggest problems and fix them (before and after numbers)"],
    ["/chords", "The chords of the selected track, bar by bar"],
    ["/versions", "Two or three versions of a part to pick from: /versions a bass line for the chorus"],
    ["/sounds", "Find sounds in your folders: /sounds punchy kick"],
    ["/plan", "Plan a big job first and wait for your OK: /plan arrange the song into verse, chorus, bridge"],
    ["/remember", "Keep a note with this song: /remember the vocal is the star, keep it upfront"],
    ["/memory", "See and edit what Fanan AI keeps with this song"],
    ["/forget", "Clear the song's memory"],
    ["/show", "Show me: Fanan AI points at the screen and teaches you, instead of doing it"],
    ["/skills", "Open your own skills' folder (a .md file each); use one with /its-name"],
    ["/help", "These commands"],
  ];

  let localNote = "";   // a line from the page itself, under the conversation until the next request
  function slashCommand(text) {
    const [head, ...restWords] = text.split(/\s+/);
    const name = head.toLowerCase();
    const rest = restWords.join(" ").trim();
    switch (name) {
      case "/help":     localNote = SLASH.map(([c, about]) => `${c}  ${about}`).join("\n"); render(); return null;
      case "/memory":   openMemory(true); return null;
      case "/forget":   if (window.confirm("Clear what Fanan AI keeps with this song?")) Hub.send("aiExtras", { action: "memory", text: "" }); return null;
      case "/remember":
        if (!rest) { openMemory(true); return null; }
        Hub.send("aiExtras", { action: "memory", text: (state.memory ? state.memory + "\n" : "") + rest });
        localNote = "Kept with the song: " + rest; render(); return null;
      case "/show": case "/tutor":
        Hub.send("aiExtras", { action: "tutor", on: !state.tutor });
        localNote = state.tutor ? "Show me is off: Fanan AI does it for you again." : "Show me is on: ask how to do something, and Fanan AI points the way.";
        render(); return null;
      case "/skills":   Hub.send("aiExtras", { action: "openSkills" }); localNote = "Your skills' folder: write a .md file there, then use it with /its-name."; render(); return null;
      case "/mixcheck":
        return "Check my mix: measure_mix first, then tell me the three biggest problems with their numbers, fix them (EQ, levels, compression; "
             + "on the Analog Board when it mixes the song), measure again and show the before and after numbers side by side." + (rest ? " Also: " + rest : "");
      case "/chords":   return "Detect the chords (detect_chords) of " + (rest || "the selected track") + " and tell me them bar by bar.";
      case "/versions": return "Write two or three versions (write_versions) of " + (rest || "the part we're working on") + ", each a different idea.";
      case "/sounds":   return "Find sounds (find_sounds) for: " + (rest || "what this song needs next") + ". List the best few; import one only when I say.";
      case "/plan":     return "Plan this first with show_plan and wait for my OK before doing anything: " + rest;
      default:
        // One of the user's own skills, by its name.
        return `Read my skill "${head.slice(1)}" (read_skill) and follow it` + (rest ? ` for this: ${rest}` : ".");
    }
  }

  function renderSlash() {
    const box = $("ai-slash");
    const text = $("ai-input").value;
    const typing = /^\/\S*$/.test(text);
    box.replaceChildren();
    box.hidden = !typing;
    if (!typing) return;
    for (const [command, about] of SLASH.filter(([c]) => c.startsWith(text.toLowerCase()))) {
      const item = element("button", "ai-slash-item");
      item.type = "button";
      item.append(element("b", "", command), element("span", "", about));
      item.addEventListener("mousedown", (event) => { event.preventDefault(); $("ai-input").value = command + " "; renderSlash(); $("ai-input").focus(); });
      box.appendChild(item);
    }
    box.hidden = !box.children.length;
  }

  Hub.on("remoteState", (data) => {
    remote = { ...remote, ...data };
    renderRemote();
  });

  Hub.on("voiceState", (data) => {
    voice = { ...voice, ...data };
    renderVoice();
  });

  // ---------------------------------------------------------------- the AI Assistant window
  const GEOMETRY_KEY = "sonify.aiAssistant.geometry";
  const MIN_W = 320, MIN_H = 300, EDGE = 8;
  let windowOpen = false;
  let geometry = null;   // { left, top, width, height }, in the page's pixels

  /** A studio whose page is Sonify's own window (it would cover the assistant). */
  const covered = () => document.body.classList.contains("creator-mode") || document.body.classList.contains("web-mode");

  /** Where it may be: under the top bar, over the transport, inside the window. */
  function bounds() {
    const bar = $("top-bar"), transport = $("transport");
    const top = (bar ? bar.getBoundingClientRect().bottom : 0) + 4;
    const bottom = window.innerHeight - (transport ? transport.offsetHeight : 0) - 4;
    return { left: EDGE, top, right: window.innerWidth - EDGE, bottom: Math.max(top + 120, bottom) };
  }

  /** The first time: at the lower right, over the transport's button. */
  function firstGeometry() {
    const b = bounds();
    const width = Math.min(440, b.right - b.left), height = Math.min(620, b.bottom - b.top);
    return { left: b.right - width, top: b.bottom - height, width, height };
  }

  function fit(g) {
    const b = bounds();
    const width = Hub.clamp(g.width, Math.min(MIN_W, b.right - b.left), b.right - b.left);
    const height = Hub.clamp(g.height, Math.min(MIN_H, b.bottom - b.top), b.bottom - b.top);
    return { left: Hub.clamp(g.left, b.left, b.right - width), top: Hub.clamp(g.top, b.top, b.bottom - height), width, height };
  }

  function place() {
    geometry = fit(geometry || firstGeometry());
    const box = $("ai-window");
    box.style.left = `${Math.round(geometry.left)}px`;
    box.style.top = `${Math.round(geometry.top)}px`;
    box.style.width = `${Math.round(geometry.width)}px`;
    box.style.height = `${Math.round(geometry.height)}px`;
  }

  function saveGeometry() {
    try { localStorage.setItem(GEOMETRY_KEY, JSON.stringify(geometry)); } catch (error) { /* no storage here */ }
  }

  function loadGeometry() {
    try {
      const g = JSON.parse(localStorage.getItem(GEOMETRY_KEY) || "null");
      if (g && [g.left, g.top, g.width, g.height].every((v) => typeof v === "number" && isFinite(v))) geometry = g;
    } catch (error) { /* no storage here */ }
  }

  function renderWindow() {
    const away = covered();
    $("ai-window").hidden = !windowOpen || away;
    const button = $("ai-window-button");
    button.setAttribute("aria-pressed", String(windowOpen));
    button.disabled = away;
    button.title = away ? "AI Assistant: open it from any other studio (this studio's page is a window of its own, over the page)"
                        : windowOpen ? "AI Assistant: click to close it (the conversation stays)"
                        : "AI Assistant: Fanan AI in a window over the studio. Ask in words and it does the work in your song";
  }

  function openWindow() {
    if (covered()) return;
    windowOpen = true;
    renderWindow();
    place();
    render();
    const log = $("ai-log");
    log.scrollTop = log.scrollHeight;   // the latest is at the bottom
    if (!$("ai-input").disabled) $("ai-input").focus();
  }

  function closeWindow() {
    windowOpen = false;
    const box = $("ai-window");
    if (box.contains(document.activeElement)) document.activeElement.blur();
    renderWindow();
  }

  const toggleWindow = () => (windowOpen ? closeWindow() : openWindow());

  /** Its bar moves it, its corner sizes it (kept for next time). */
  function dragFrom(event, sizing) {
    if (event.button !== 0 || (!sizing && event.target.closest("button"))) return;
    event.preventDefault();
    const handle = event.currentTarget;
    const start = { x: event.clientX, y: event.clientY, g: { ...geometry } };
    handle.setPointerCapture(event.pointerId);
    $("ai-window").classList.add("moving");

    const move = (e) => {
      const dx = e.clientX - start.x, dy = e.clientY - start.y, g = start.g;
      if (sizing) {
        const b = bounds();
        geometry = fit({ left: g.left, top: g.top, width: Math.min(g.width + dx, b.right - g.left), height: Math.min(g.height + dy, b.bottom - g.top) });
      } else {
        geometry = fit({ ...g, left: g.left + dx, top: g.top + dy });
      }
      place();
    };
    const end = () => {
      handle.removeEventListener("pointermove", move);
      handle.removeEventListener("pointerup", end);
      handle.removeEventListener("pointercancel", end);
      $("ai-window").classList.remove("moving");
      saveGeometry();
    };
    handle.addEventListener("pointermove", move);
    handle.addEventListener("pointerup", end);
    handle.addEventListener("pointercancel", end);
  }

  Hub.commands.aiAssistant = toggleWindow;
  Hub.on("studio", renderWindow);

  Hub.ai = { state: () => state, voice: () => voice, remote: () => remote, renderAnswer,
             open: openWindow, close: closeWindow, toggle: toggleWindow, isOpen: () => windowOpen };

  Hub.on("ready", () => {
    $("ai-input").dir = "auto";
    $("ai-flag").addEventListener("change", () => { renderFlag(); $("ai-input").focus(); });
    renderFlag();
    $("ai-send").addEventListener("click", send);
    $("ai-stop").addEventListener("click", () => Hub.send("aiStop"));
    $("ai-clear").addEventListener("click", () => Hub.send("aiClear"));
    $("ai-deep").addEventListener("click", () => Hub.send("aiSettings", { deep: !state.deep }));

    // Who answers.
    $("ai-brain-button").addEventListener("click", () => openBrain());
    $("ai-brain-close").addEventListener("click", () => openBrain(false));
    for (const radio of document.querySelectorAll('input[name="ai-brain-kind"]')) {
      radio.addEventListener("change", () => {
        brainResult = "";
        Hub.send("aiBrain", { kind: radio.value });
        if (radio.value === "local") Hub.send("aiBrain", { action: "models" });
      });
    }
    $("ai-brain-server").addEventListener("change", (event) => {
      brainModels = [];
      Hub.send("aiBrain", { localServer: event.target.value });
      Hub.send("aiBrain", { action: "models" });
    });
    $("ai-brain-url").addEventListener("change", (event) => {
      brainModels = [];
      Hub.send("aiBrain", { localUrl: event.target.value.trim() });
      Hub.send("aiBrain", { action: "models" });
    });
    $("ai-brain-model").addEventListener("change", (event) => Hub.send("aiBrain", { localModel: event.target.value }));
    $("ai-brain-context").addEventListener("change", (event) => Hub.send("aiBrain", { localContext: Number(event.target.value) }));
    $("ai-brain-refresh").addEventListener("click", () => { brainResult = "Asking the server…"; renderBrain(); Hub.send("aiBrain", { action: "models" }); });
    const saveKey = () => {
      const key = $("ai-brain-apikey").value.trim();
      if (!key) return;
      $("ai-brain-apikey").value = "";
      brainResult = "";
      Hub.send("aiBrain", { apiKey: key });
    };
    $("ai-brain-savekey").addEventListener("click", saveKey);
    $("ai-brain-apikey").addEventListener("keydown", (event) => { if (event.key === "Enter") { event.preventDefault(); saveKey(); } });
    $("ai-brain-removekey").addEventListener("click", () => {
      if (window.confirm("Remove the saved Anthropic key from this computer?")) Hub.send("aiBrain", { apiKey: "" });
    });
    $("ai-brain-test").addEventListener("click", () => { brainResult = "Testing…"; renderBrain(); Hub.send("aiBrain", { action: "test" }); });
    $("ai-input").addEventListener("keydown", (event) => {
      if (event.key === "Enter" && !event.shiftKey) {
        event.preventDefault();
        send();
      } else if (event.key === "Escape" && !$("ai-slash").hidden) {
        event.stopPropagation();
        $("ai-slash").hidden = true;
      }
    });
    $("ai-input").addEventListener("input", renderSlash);
    $("ai-input").addEventListener("blur", () => setTimeout(() => { $("ai-slash").hidden = true; }, 150));

    // Sonify for other AI apps (MCP).
    $("ai-mcp-on").addEventListener("change", (event) => Hub.send("aiBrain", { action: "mcp", on: event.target.checked }));
    $("ai-mcp-new").addEventListener("click", () => {
      if (window.confirm("Make a new token? Apps given the old one can't connect until you give them the new one.")) Hub.send("aiBrain", { action: "mcp", newToken: true });
    });
    $("ai-mcp-copy").addEventListener("click", () => {
      const mcp = state.mcp || {};
      if (!mcp.url) return;
      const setup = JSON.stringify({ mcpServers: { sonify: { type: "http", url: mcp.url, headers: { Authorization: `Bearer ${mcp.token}` } } } }, null, 2);
      navigator.clipboard.writeText(setup).then(() => Hub.toast("Copied: paste it into the app's MCP settings."), () => Hub.toast("Couldn't copy."));
    });

    // Show me, and the song's memory.
    $("ai-tutor").addEventListener("click", () => Hub.send("aiExtras", { action: "tutor", on: !state.tutor }));
    $("ai-memory-button").addEventListener("click", () => openMemory());
    $("ai-memory-close").addEventListener("click", () => openMemory(false));
    $("ai-memory-save").addEventListener("click", () => {
      Hub.send("aiExtras", { action: "memory", text: $("ai-memory-text").value.trim() });
      openMemory(false);
    });
    $("ai-memory-clear").addEventListener("click", () => {
      if (window.confirm("Clear what Fanan AI keeps with this song?")) { Hub.send("aiExtras", { action: "memory", text: "" }); openMemory(false); }
    });
    $("ai-memory-skills").addEventListener("click", () => Hub.send("aiExtras", { action: "openSkills" }));
    $("voice-toggle").addEventListener("click", () => {
      voice = { ...voice, enabled: !voice.enabled };
      renderVoice();
      Hub.send("voiceSettings", { enabled: voice.enabled });
    });
    $("voice-input").addEventListener("change", (event) => {
      voice = { ...voice, input: Number(event.target.value) };
      Hub.send("voiceSettings", { input: voice.input });
    });
    $("remote-toggle").addEventListener("click", () => {
      remote = { ...remote, enabled: !remote.enabled, connected: false };
      renderRemote();
      Hub.send("remoteSettings", { enabled: remote.enabled });
    });
    $("remote-new-key").addEventListener("click", () => {
      if (window.confirm("Make a new pairing code? Phones paired before will have to scan the QR code again."))
        Hub.send("remoteSettings", { newKey: true });
    });

    // The page's commands, for Fanan AI, once every part of the page has added its own.
    setTimeout(() => Hub.send("aiCommandList", { names: Object.keys(Hub.commands).sort() }), 0);

    loadGeometry();
    $("ai-window-button").addEventListener("click", toggleWindow);
    $("ai-window-close").addEventListener("click", closeWindow);
    $("ai-window-bar").addEventListener("pointerdown", (event) => dragFrom(event, false));
    $("ai-window-bar").addEventListener("dblclick", (event) => {
      if (event.target.closest("button")) return;
      geometry = firstGeometry();   // back to where it starts
      place();
      saveGeometry();
    });
    $("ai-window-grip").addEventListener("pointerdown", (event) => dragFrom(event, true));
    $("ai-window").addEventListener("keydown", (event) => {
      if (event.key === "Escape") {
        event.preventDefault();
        event.stopPropagation();
        closeWindow();
      }
    });
    window.addEventListener("resize", () => { if (windowOpen && geometry) place(); });

    render();
    renderVoice();
    renderRemote();
    renderWindow();
  });
})();
