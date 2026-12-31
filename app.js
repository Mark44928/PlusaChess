import { Chess } from "./vendor/chess.js";
import { BOTS, PUZZLES, CHALLENGES, OPENINGS, COACHES, reportRating, tacticsScore, reportTakeaways, puzzleTier, puzzlePointsFor } from "./data.js";
import { Stockfish } from "./engine.js";

const $ = (sel) => document.querySelector(sel);
const $$ = (sel) => [...document.querySelectorAll(sel)];
const FILES = "abcdefgh";
const WIN_LINES = new Set();
const STORE_PUZZLES = "plusachess_web_puzzles";
const STORE_PUZZLE_SESSION = "plusachess_web_puzzle_session";
const STORE_PUZZLE_POINTS = "plusachess_web_puzzle_points";
const STORE_LEARN = "plusachess_web_learn";
const STORE_LEARN_IDX = "plusachess_web_learn_idx";
const PUZZLE_ORDER_VERSION = 2;
const PUZZLE_OLD_TO_NEW = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 25, 20, 43, 48, 21, 22, 44, 26, 45, 46, 23, 24, 47, 27];
function migratePuzzleProgress() {
  try {
    if (localStorage.getItem("plusachess_web_puzzle_order") === String(PUZZLE_ORDER_VERSION)) return;
    const raw = JSON.parse(localStorage.getItem(STORE_PUZZLES) || "[]");
    if (Array.isArray(raw)) {
      const mapped = [...new Set(raw.filter(Number.isInteger).map((i) => PUZZLE_OLD_TO_NEW[i]).filter(Number.isInteger))];
      localStorage.setItem(STORE_PUZZLES, JSON.stringify(mapped));
    }
    const session = JSON.parse(localStorage.getItem(STORE_PUZZLE_SESSION) || "null");
    if (session && Number.isInteger(session.idx) && PUZZLE_OLD_TO_NEW[session.idx] !== undefined) {
      session.idx = PUZZLE_OLD_TO_NEW[session.idx];
      localStorage.setItem(STORE_PUZZLE_SESSION, JSON.stringify(session));
    }
    localStorage.setItem("plusachess_web_puzzle_order", String(PUZZLE_ORDER_VERSION));
  } catch { /* ignore storage errors */ }
}
const KILO_BASE = "https://ai-gateway.kilo.ai/api/v1";
const KILO_CACHE = "plusachess_kilo_models";
const START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
const THEMES = ["green", "blue", "purple", "wood", "ocean", "slate", "night"];
const TIME_CONTROLS = [
  { id: "off", label: "Off (untimed)", base: 0, inc: 0 },
  { id: "1+0", label: "1+0 Bullet", base: 60, inc: 0 },
  { id: "3+0", label: "3+0 Blitz", base: 180, inc: 0 },
  { id: "3+2", label: "3+2 Blitz", base: 180, inc: 2 },
  { id: "5+0", label: "5+0 Blitz", base: 300, inc: 0 },
  { id: "5+3", label: "5+3 Blitz", base: 300, inc: 3 },
  { id: "10+0", label: "10+0 Rapid", base: 600, inc: 0 },
  { id: "10+5", label: "10+5 Rapid", base: 600, inc: 5 },
  { id: "15+10", label: "15+10 Rapid", base: 900, inc: 10 },
  { id: "30+0", label: "30+0 Classical", base: 1800, inc: 0 },
];
const CLOCK_MODES = new Set(["pvp", "bot", "blind", "kilo"]);
function timeControlById(id) {
  return TIME_CONTROLS.find((t) => t.id === id) || TIME_CONTROLS.find((t) => t.id === "10+0") || TIME_CONTROLS[0];
}
const EMPTY_CLOCKS = () => ({ w: 0, b: 0, inc: 0, base: 0, running: false, last: 0 });

const chess = new Chess();
const viewChess = new Chess();
const engine = new Stockfish();
let engineStatus = "loading";
let engineFailedAt = 0;
const state = {
  mode: "pvp",
  orientation: "w",
  selected: null,
  lastMove: null,
  gameOver: false,
  busy: false,
  blind: false,
  botIdx: 6,
  humanSide: "w",
  battleWhite: 6,
  battleBlack: 0,
  battleRunning: false,
  puzzleIdx: 0,
  puzzleStep: 0,
  puzzleSolved: loadSolved(),
  puzzlePoints: loadPuzzlePoints(),
  learnIdx: loadLearnIdx(),
  learnStep: 0,
  learnHints: 0,
  learnSolved: loadLearnSolved(),
  coachSeq: 0,
  coachStats: {},
  coachMsg: "",
  coachVerdict: "",
  coachTipBusy: false,
  coachBest: null,
  kiloModels: [],
  kiloModel: "",
  kiloSide: "w",
  kiloLoadState: "idle",
  redo: [],
  hint: null,
  evalScore: null,
  chatTimer: 0,
  gen: 0,
  startFen: START_FEN,
  games: {},
  soundOn: true,
  arrows: [],
  highlights: new Set(),
  hintBusy: false,
  analyseBusy: false,
  reviewBusy: false,
  reviewRun: 0,
  reviewCache: null,
  autoTimer: 0,
  autoToken: 0,
  viewPly: null,
  clocks: EMPTY_CLOCKS(),
  clockTimer: 0,
  settings: loadSettings(),
};

function loadSettings() {
  const defaults = {
    showCoords: true,
    showLegal: true,
    showLast: true,
    autoQueen: false,
    animate: true,
    boardSize: 640,
    focusMode: false,
    rotateOnMove: false,
    autoAnalyse: true,
    coach: false,
    coachId: "nora",
    coachArrows: true,
    timeControl: "10+0",
  };
  try {
    const raw = JSON.parse(localStorage.getItem("plusachess_settings") || "null");
    if (!raw || typeof raw !== "object") return defaults;
    return {
      showCoords: raw.showCoords !== false,
      showLegal: raw.showLegal !== false,
      showLast: raw.showLast !== false,
      autoQueen: raw.autoQueen === true,
      animate: raw.animate !== false,
      boardSize: Math.max(360, Math.min(820, Number.isFinite(Number(raw.boardSize)) ? Number(raw.boardSize) : 640)),
      focusMode: raw.focusMode === true,
      rotateOnMove: raw.rotateOnMove === true,
      autoAnalyse: raw.autoAnalyse !== false,
      coach: raw.coach === true,
      coachId: COACHES.some((c) => c.id === raw.coachId) ? raw.coachId : "nora",
      coachArrows: raw.coachArrows !== false,
      timeControl: TIME_CONTROLS.some((t) => t.id === raw.timeControl) ? raw.timeControl : "10+0",
    };
  } catch {
    return defaults;
  }
}

function saveSettings() {
  try {
    localStorage.setItem("plusachess_settings", JSON.stringify(state.settings));
  } catch {
    /* ignore */
  }
}

function applySettings() {
  const s = state.settings;
  document.documentElement.style.setProperty("--board-max", `${s.boardSize}px`);
  document.body.classList.toggle("no-anim", !s.animate);
  document.body.classList.toggle("focus-mode", !!s.focusMode);
  const focusBtn = $("#btn-focus");
  if (focusBtn) {
    const use = focusBtn.querySelector("use");
    if (use) use.setAttribute("href", s.focusMode ? "#i-minimize" : "#i-focus");
    focusBtn.title = s.focusMode ? "Exit focus mode" : "Focus mode (hide side panel)";
    focusBtn.setAttribute("aria-pressed", s.focusMode ? "true" : "false");
  }
}

// ── clocks & history browsing ────────────────────────────────────────────
function formatClock(ms) {
  const clamped = Math.max(0, ms);
  const totalSec = Math.floor(clamped / 1000);
  const m = Math.floor(totalSec / 60);
  const s = totalSec % 60;
  if (clamped <= 9999) {
    const tenth = Math.floor((clamped % 1000) / 100);
    return `${m}:${String(s).padStart(2, "0")}.${tenth}`;
  }
  if (m >= 60) return `${Math.floor(m / 60)}:${String(m % 60).padStart(2, "0")}:${String(s).padStart(2, "0")}`;
  return `${m}:${String(s).padStart(2, "0")}`;
}

function stopClock(reset = false) {
  if (state.clockTimer) {
    clearInterval(state.clockTimer);
    state.clockTimer = 0;
  }
  if (state.clocks) state.clocks.running = false;
  if (reset) state.clocks = EMPTY_CLOCKS();
}

function startClockTimer() {
  if (state.clockTimer) clearInterval(state.clockTimer);
  if (!state.clocks || !state.clocks.base) return;
  state.clocks.running = true;
  state.clocks.last = performance.now();
  state.clockTimer = setInterval(clockTick, 100);
}

function initClocks() {
  stopClock(true);
  const tc = timeControlById(state.settings.timeControl);
  if (!CLOCK_MODES.has(state.mode) || !tc.base || state.gameOver) {
    renderClocks();
    return;
  }
  state.clocks = {
    w: tc.base * 1000,
    b: tc.base * 1000,
    inc: tc.inc * 1000,
    base: tc.base * 1000,
    running: true,
    last: performance.now(),
  };
  state.clockTimer = setInterval(clockTick, 100);
  renderClocks();
}

function clockTick() {
  const c = state.clocks;
  if (!c || !c.running || state.gameOver || !CLOCK_MODES.has(state.mode)) return;
  const now = performance.now();
  // Dialogs (help, settings, PGN/FEN, promotion…) do NOT pause the clock:
  // pulling up a dialog mid-game must never freeze the opponent's timer.
  let dt = now - (c.last || now);
  c.last = now;
  if (!Number.isFinite(dt) || dt < 0) dt = 0;
  dt = Math.min(dt, 2000); // hidden-tab intervals stay fair instead of flagging instantly
  const turn = chess.turn();
  c[turn] -= dt;
  if (c[turn] <= 0) {
    c[turn] = 0;
    const loser = turn === "w" ? "White" : "Black";
    const winner = turn === "w" ? "Black" : "White";
    stopClock();
    finishGame(`${winner} wins on time`, `${loser} ran out of time.`);
    return;
  }
  renderClocks();
}

function renderClocks() {
  const c = state.clocks;
  const tc = timeControlById(state.settings.timeControl);
  const show = !!(c && c.base > 0 && CLOCK_MODES.has(state.mode));
  const topColor = state.orientation === "w" ? "b" : "w";
  const bottomColor = state.orientation === "w" ? "w" : "b";
  const paint = (sel, color) => {
    const el = $(sel);
    if (!el) return;
    el.classList.toggle("show", show);
    if (!show) return;
    const ms = Math.max(0, c[color] || 0);
    el.textContent = formatClock(ms);
    el.classList.toggle("active", !!c.running && !state.gameOver && chess.turn() === color);
    el.classList.toggle("low", ms <= 30000);
    el.title = `${color === "w" ? "White" : "Black"} clock · ${tc.label}`;
  };
  paint("#clock-top", topColor);
  paint("#clock-bottom", bottomColor);
}

function addClockIncrement(color) {
  const c = state.clocks;
  if (!c || !c.running || !c.inc) return;
  c[color] += c.inc;
}

function shownBoard() {
  return state.viewPly !== null ? viewChess : chess;
}

function syncPreviewBoard() {
  if (state.viewPly === null) return;
  const hist = chess.history({ verbose: true });
  state.viewPly = Math.max(0, Math.min(hist.length - 1, state.viewPly));
  try {
    viewChess.load(state.startFen || START_FEN);
    for (let i = 0; i < state.viewPly; i++) {
      const m = hist[i];
      const promo = m.promotion || undefined;
      viewChess.move({ from: m.from, to: m.to, ...(promo ? { promotion: promo } : {}) });
    }
  } catch {
    state.viewPly = null;
  }
}

function goToPly(ply) {
  const hist = chess.history();
  if (!hist.length) {
    state.viewPly = null;
    renderBoard();
    return;
  }
  if (ply === null || ply >= hist.length) {
    state.viewPly = null;
    state.selected = null;
    renderBoard();
    renderStatus();
    // renderStatus() skips its status text once gameOver, so restore the
    // result line instead of leaving "Reviewing move …" on screen.
    if (state.gameOver && state.resultStatus) {
      setStatus(state.resultStatus.text, state.resultStatus.kind);
    }
    return;
  }
  state.viewPly = Math.max(0, Math.min(hist.length - 1, ply));
  state.selected = null;
  syncPreviewBoard();
  if (state.viewPly === null) {
    renderBoard();
    return;
  }
  renderBoard();
  setStatus(
    `Reviewing move ${state.viewPly} of ${hist.length}${state.viewPly === 0 ? " (start position)" : ""} — press End or Live to return.`,
    "warn"
  );
}

function stepPly(delta) {
  const hist = chess.history();
  if (!hist.length) return;
  const cur = state.viewPly === null ? hist.length : state.viewPly;
  const next = cur + delta;
  if (next >= hist.length) goToPly(null);
  else goToPly(Math.max(0, next));
}

engine.onError = () => {
  engineStatus = "error";
  engineFailedAt = Date.now();
  updateEngineBadge();
};

let drag = null;
let annotDraft = null;
let suppressClick = false;
let soundCtx = null;

function playSound(kind) {
  if (!state.soundOn) return;
  try {
    const Ctor = window.AudioContext || window.webkitAudioContext;
    if (!Ctor) return;
    soundCtx = soundCtx || new Ctor();
    if (soundCtx.state === "suspended") soundCtx.resume();
    const t = soundCtx.currentTime;
    const tones = {
      move: { freq: 320, wave: "triangle", dur: 0.13, vol: 0.05, endMul: 0.78 },
      capture: { freq: 190, wave: "sawtooth", dur: 0.14, vol: 0.055, endMul: 0.72 },
      castle: { freq: 260, wave: "triangle", dur: 0.18, vol: 0.05, endMul: 1.18 },
      promote: { freq: 420, wave: "triangle", dur: 0.2, vol: 0.055, endMul: 1.35 },
      check: { freq: 540, wave: "triangle", dur: 0.15, vol: 0.055, endMul: 0.86 },
      end: { freq: 250, wave: "triangle", dur: 0.32, vol: 0.06, endMul: 0.55 },
      illegal: { freq: 150, wave: "square", dur: 0.12, vol: 0.035, endMul: 0.8 },
    };
    const spec = tones[kind] || tones.move;
    const osc = soundCtx.createOscillator();
    const gain = soundCtx.createGain();
    osc.type = spec.wave;
    osc.frequency.setValueAtTime(spec.freq, t);
    osc.frequency.exponentialRampToValueAtTime(spec.freq * spec.endMul, t + spec.dur * 0.65);
    gain.gain.setValueAtTime(spec.vol, t);
    gain.gain.exponentialRampToValueAtTime(0.0001, t + spec.dur);
    osc.connect(gain).connect(soundCtx.destination);
    osc.start(t);
    osc.stop(t + spec.dur + 0.01);
  } catch {
    /* audio unavailable */
  }
}

function syncSoundButton() {
  const b = $("#btn-sound");
  if (b) {
    b.classList.toggle("muted", !state.soundOn);
    b.title = state.soundOn ? "Mute move sounds" : "Enable move sounds";
    b.setAttribute("aria-label", b.title);
    b.setAttribute("aria-pressed", state.soundOn ? "true" : "false");
  }
}

function loadSolved() {
  migratePuzzleProgress();
  try {
    const raw = JSON.parse(localStorage.getItem(STORE_PUZZLES) || "[]");
    if (!Array.isArray(raw)) return new Set();
    return new Set(raw.filter((n) => Number.isInteger(n) && n >= 0 && n < PUZZLES.length));
  } catch {
    return new Set();
  }
}
function saveSolved() {
  try {
    localStorage.setItem(STORE_PUZZLES, JSON.stringify([...state.puzzleSolved]));
  } catch {
    /* ignore */
  }
}
function loadPuzzlePoints() {
  try {
    const raw = JSON.parse(localStorage.getItem(STORE_PUZZLE_POINTS) || "null");
    if (raw && Number.isFinite(raw.points)) {
      return { points: Math.max(0, Math.round(raw.points)), streak: Math.max(0, raw.streak || 0), best: Math.max(0, raw.best || 0) };
    }
  } catch {
    /* ignore */
  }
  return { points: 0, streak: 0, best: 0 };
}
function savePuzzlePoints() {
  try {
    localStorage.setItem(STORE_PUZZLE_POINTS, JSON.stringify(state.puzzlePoints));
  } catch {
    /* ignore */
  }
}
function syncPuzzlePoints() {
  const el = $("#puzzle-points");
  if (!el) return;
  const pp = state.puzzlePoints || { points: 0, streak: 0, best: 0 };
  if (state.mode === "puzzle") {
    const t = puzzleTier(pp.points);
    el.textContent = `${t.name} · ${pp.points} pts · streak ${pp.streak}${t.nextName ? ` · ${t.nextName} at ${t.next}` : " · max tier"}`;
    el.style.display = "inline-flex";
  } else {
    el.style.display = "none";
  }
}
function breakPuzzleStreak() {
  if (!state.puzzlePoints.streak) return;
  state.puzzlePoints.streak = 0;
  savePuzzlePoints();
  syncPuzzlePoints();
}
function loadPuzzleSession() {
  try {
    const raw = JSON.parse(localStorage.getItem(STORE_PUZZLE_SESSION) || "null");
    if (!raw || typeof raw !== "object") return null;
    if (!Number.isInteger(raw.idx) || raw.idx < 0 || raw.idx >= PUZZLES.length) return null;
    if (!Array.isArray(raw.moves) || !raw.moves.every((m) => typeof m === "string")) return null;
    if (!Number.isInteger(raw.step) || raw.step < 0) return null;
    return { idx: raw.idx, step: raw.step, moves: raw.moves.slice(0, 200) };
  } catch {
    return null;
  }
}
function savePuzzleSession() {
  if (state.mode !== "puzzle" || state.gameOver) return;
  try {
    localStorage.setItem(
      STORE_PUZZLE_SESSION,
      JSON.stringify({
        idx: state.puzzleIdx,
        step: state.puzzleStep,
        moves: chess.history({ verbose: true }).map(moveToUci),
      })
    );
  } catch {
    /* ignore */
  }
}
function clearPuzzleSession() {
  try {
    localStorage.removeItem(STORE_PUZZLE_SESSION);
  } catch {
    /* ignore */
  }
}
function loadLearnSolved() {
  try {
    const raw = JSON.parse(localStorage.getItem(STORE_LEARN) || "[]");
    return new Set(
      Array.isArray(raw)
        ? raw.filter((i) => Number.isInteger(i) && i >= 0 && i < CHALLENGES.length)
        : []
    );
  } catch {
    return new Set();
  }
}
function saveLearnSolved() {
  try {
    localStorage.setItem(STORE_LEARN, JSON.stringify([...state.learnSolved]));
  } catch {
    /* ignore */
  }
}
function loadLearnIdx() {
  try {
    const v = Number(localStorage.getItem(STORE_LEARN_IDX));
    return Number.isInteger(v) && v >= 0 && v < CHALLENGES.length ? v : 0;
  } catch {
    return 0;
  }
}
function saveLearnIdx() {
  try {
    localStorage.setItem(STORE_LEARN_IDX, String(state.learnIdx));
  } catch {
    /* ignore */
  }
}

function setStatus(text, kind = "") {
  for (const sel of ["#status", "#status-mobile"]) {
    const el = $(sel);
    if (!el) continue;
    el.textContent = text;
    el.className = (sel === "#status-mobile" ? "status status-mobile" : "status") + (kind ? " " + kind : "");
  }
}
const MODE_INFO = {
  pvp: "Pass & Play — two players share this screen. Make a move, then hand over the device.",
  bot: "VS Bot — play a computer opponent. Pick the bot and your colour below.",
  blind: "Blindfold — the board is hidden. Type moves like e2e4 or Nf3 and press Play.",
  battle: "Battle — watch two bots or Stockfish play each other. Press Start battle.",
  puzzle: "Puzzles — find the winning move. Tap a piece, then a highlighted square. Hint gives a nudge, Undo takes back a move, Restart/Next are in the panel. Progress saves automatically.",
  learn: "Learn — guided challenges across Basics, Tactics and Endgames. Make the move shown by the goal; Hint reveals three progressive nudges and solving shows the explanation. Use Restart/Next in the panel; progress saves automatically.",
  kilo: "Kilo AI — chat with a free AI opponent. Pick a model and your colour below.",
};
function updateModeHelp() {
  const el = $("#mode-help");
  if (el) el.textContent = MODE_INFO[state.mode] || "";
  const tips = $("#quick-tips");
  if (tips) tips.style.display = state.mode === "blind" ? "none" : "";
}
function setChat(text) {
  $("#chat").textContent = text || "";
}
function botAt(i) {
  return BOTS[((i % BOTS.length) + BOTS.length) % BOTS.length];
}
function humanColorFor(mode = state.mode) {
  if (mode === "bot" || mode === "blind") return state.humanSide;
  if (mode === "kilo") return state.kiloSide;
  return null;
}
function botNameFor(mode) {
  if (mode === "battle") {
    return `${botAt(state.battleWhite).name} (White) vs ${botAt(state.battleBlack).name} (Black)`;
  }
  if (mode === "kilo") {
    return `Kilo · ${state.kiloModel || "no model"} · you play ${state.kiloSide === "w" ? "White" : "Black"}`;
  }
  if (mode === "pvp" || mode === "puzzle" || mode === "learn") return "";
  return `${botAt(state.botIdx).name} · you play ${state.humanSide === "w" ? "White" : "Black"}`;
}

function updateEngineBadge() {
  const badge = $("#engine-badge");
  if (engineStatus === "ready") {
    badge.textContent = "Stockfish ready";
    badge.style.color = "var(--ok)";
  } else if (engineStatus === "error") {
    badge.textContent = "Stockfish unavailable";
    badge.style.color = "var(--err)";
  } else {
    badge.textContent = "Stockfish loading…";
    badge.style.color = "var(--muted)";
  }
}

let engineInitPromise = null;
function ensureEngine() {
  if (engineStatus === "ready" && engine.ready) return Promise.resolve(true);
  if (engineStatus === "ready" && !engine.ready) engineStatus = "loading";
  if (engineStatus === "error") {
    if (Date.now() - engineFailedAt < 12000) return Promise.resolve(false);
    engineStatus = "loading";
  }
  if (engineInitPromise) return engineInitPromise;
  engineStatus = "loading";
  updateEngineBadge();
  engineInitPromise = engine
    .init()
    .then(() => {
      engineStatus = "ready";
      engineFailedAt = 0;
    })
    .catch((err) => {
      console.error("Stockfish init failed", err);
      engineStatus = "error";
      engineFailedAt = Date.now();
    })
    .finally(() => {
      engineInitPromise = null;
      updateEngineBadge();
    })
    .then(() => engineStatus === "ready");
  return engineInitPromise;
}

function isHumanTurn() {
  if (state.gameOver || state.busy) return false;
  if (state.mode === "pvp") return true;
  const hc = humanColorFor();
  if (hc) return chess.turn() === hc;
  if (state.mode === "puzzle") return state.puzzleStep % 2 === 0;
  if (state.mode === "learn") return state.learnStep % 2 === 0;
  return false;
}

function moveToUci(m) {
  return m.from + m.to + (m.promotion || "");
}
function uciToMove(uci) {
  if (!uci || uci.length < 4) return null;
  const from = uci.slice(0, 2);
  const to = uci.slice(2, 4);
  const promotion = uci.length > 4 ? uci[4] : undefined;
  return { from, to, ...(promotion ? { promotion } : {}) };
}
function findLegal(from, to, promotion) {
  return chess.moves({ verbose: true }).find(
    (m) => m.from === from && m.to === to && (!promotion || m.promotion === promotion)
  );
}

// Scripted opening books for the streamer clones (mirrors src/main.cpp).
// Each line is a full SAN sequence from the start (both sides); "*" lets the
// opponent play anything. The bot follows a line only while the real history
// matches its prefix, so its signature gambit actually happens — otherwise it
// falls back to its declared Stockfish rating.
const normSan = (s) => String(s || "").replace(/[+#!?]/g, "");
const OPENING_BOOK = OPENINGS.map(([moves, name]) => ({ toks: moves.split(" "), name }));
function openingNameFor(sans) {
  if (!sans || !sans.length) return "";
  const played = sans.map(normSan);
  let best = "";
  let bestLen = 0;
  for (const e of OPENING_BOOK) {
    if (e.toks.length > played.length || e.toks.length < bestLen) continue;
    let ok = true;
    for (let i = 0; i < e.toks.length; i++) {
      if (e.toks[i] !== played[i]) { ok = false; break; }
    }
    if (ok) { bestLen = e.toks.length; best = e.name; }
  }
  return best;
}
function currentOpening() {
  return openingNameFor(chess.history());
}
const BOT_BOOKS = {
  Anny: { w: [["d4", "*", "c4"]] },
  Ritty: { w: [["e4", "c6", "d4", "d5", "Nc3", "dxe4", "Nxe4", "Nf6", "Ng5", "h6", "Nxf7"]] },
  Mevy: {
    w: [["d4", "*", "c4", "*", "Nc3"]],
    b: [["d4", "d5", "*", "e6", "*", "Nf6"]],
  },
  Rosy: {
    w: [["d4", "*", "Bf4", "*", "e3", "*", "Nf3"]],
    b: [["e4", "e5", "Nf3", "Nf6", "Nxe5", "Nc6", "Nxc6", "dxc6", "*", "Bc5", "*", "Bg4", "*", "Qd4"]],
  },
  Hiku: {
    w: [["e4", "*", "Ke2"]],
    b: [["e4", "e5", "*", "Ke7"]],
  },
};
function bookMove(bot) {
  const side = chess.turn() === "w" ? "w" : "b";
  const lines = BOT_BOOKS[bot.name] && BOT_BOOKS[bot.name][side];
  if (!lines) return null;
  const hist = chess.history().map(normSan);
  for (const line of lines) {
    if (hist.length >= line.length) continue;
    let ok = true;
    for (let i = 0; i < hist.length; i++) {
      if (line[i] !== "*" && normSan(line[i]) !== hist[i]) {
        ok = false;
        break;
      }
    }
    if (!ok) continue;
    const expected = line[hist.length];
    if (!expected || expected === "*") continue;
    const legal = chess.moves({ verbose: true }).find((m) => normSan(m.san) === normSan(expected));
    if (legal) return moveToUci(legal);
  }
  return null;
}

// ── Kilo Gateway (keyless free models) ───────────────────────────────────
// Restored from the old terminal mode (commits 77535a5 / c1a2269^): the
// gateway is OpenAI-compatible, lists free models at GET /models, and accepts
// keyless POST /chat/completions for models flagged isFree / :free. No
// Authorization header is ever sent. The reply is untrusted prose; the UCI
// candidate is validated against the legal move list before playing it.
function cacheKiloModels(list) {
  try {
    localStorage.setItem(KILO_CACHE, JSON.stringify(list));
  } catch {
    /* ignore */
  }
}
function loadCachedKiloModels() {
  try {
    const v = JSON.parse(localStorage.getItem(KILO_CACHE) || "[]");
    return Array.isArray(v) ? v.filter((x) => typeof x === "string") : [];
  } catch {
    return [];
  }
}

function populateKiloSelect() {
  const sel = $("#kilo-model");
  if (!sel) return;
  sel.innerHTML = "";
  if (!state.kiloModels.length) {
    const o = document.createElement("option");
    o.value = "";
    o.textContent = state.kiloLoadState === "loading" ? "loading…" : "no free models";
    sel.appendChild(o);
    return;
  }
  for (const id of state.kiloModels) {
    const o = document.createElement("option");
    o.value = id;
    o.textContent = id;
    sel.appendChild(o);
  }
  sel.value = state.kiloModel && state.kiloModels.includes(state.kiloModel) ? state.kiloModel : state.kiloModels[0];
}

let kiloFetchSeq = 0;
let kiloInFlight = null;
async function loadKiloModels(force = false) {
  if (state.kiloModels.length && !force) {
    populateKiloSelect();
    if (state.mode === "kilo") renderStatus();
    return;
  }
  if (!force && kiloInFlight) return kiloInFlight;
  if (!force) {
    const cached = loadCachedKiloModels();
    if (cached.length) {
      state.kiloModels = cached;
      if (!state.kiloModel || !cached.includes(state.kiloModel)) state.kiloModel = cached[0];
      state.kiloLoadState = "ready";
      populateKiloSelect();
      if (state.mode === "kilo") renderStatus();
    }
  }
  const p = (async () => {
    const seq = ++kiloFetchSeq;
    state.kiloLoadState = state.kiloModels.length ? "ready" : "loading";
    populateKiloSelect();
    if (state.mode === "kilo") renderStatus();
    const ctrl = new AbortController();
    const timer = setTimeout(() => ctrl.abort(), 15000);
    try {
      const res = await fetch(`${KILO_BASE}/models`, { headers: { Accept: "application/json" }, signal: ctrl.signal });
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const body = await res.json();
      if (seq !== kiloFetchSeq) return;
      const rows = Array.isArray(body) ? body : Array.isArray(body && body.data) ? body.data : [];
      const free = [...new Set(
        rows
          .filter((m) => m && typeof m.id === "string" && (m.isFree === true || /:free$/i.test(m.id)))
          .map((m) => m.id)
      )].sort();
      if (!free.length) throw new Error("no free models listed");
      state.kiloModels = free;
      if (!free.includes(state.kiloModel)) state.kiloModel = free[0];
      state.kiloLoadState = "ready";
      cacheKiloModels(free);
      populateKiloSelect();
      if (state.mode === "kilo") renderStatus();
    } catch (err) {
      if (seq !== kiloFetchSeq) return;
      const message = err && err.name === "AbortError" ? "request timed out" : err.message;
      state.kiloLoadState = state.kiloModels.length ? "ready" : "error";
      if (state.mode === "kilo") {
        renderStatus();
        if (force || !state.kiloModels.length) setStatus(`Kilo models: ${message}`, "err");
      }
    } finally {
      clearTimeout(timer);
    }
  })();
  if (!force) kiloInFlight = p;
  try {
    await p;
  } finally {
    if (kiloInFlight === p) kiloInFlight = null;
  }
}

function extractKiloMove(text, legalUci) {
  const legal = new Set(legalUci.map((u) => u.toLowerCase()));
  if (!text) return null;
  // tool calls / JSON replies like {"move":"e2e4"}
  const jsonMatch = String(text).match(/"(?:move|uci)"\s*:\s*"([^"]+)"/i);
  if (jsonMatch && legal.has(jsonMatch[1].toLowerCase())) return jsonMatch[1].toLowerCase();
  const re = /\b([a-h][1-8][a-h][1-8][qrbn]?)\b/gi;
  let m;
  while ((m = re.exec(text))) {
    const cand = m[1].toLowerCase();
    if (legal.has(cand)) return cand;
  }
  return null;
}

async function kiloMove(model) {
  const legal = chess.moves({ verbose: true });
  const legalUci = legal.map(moveToUci);
  const side = chess.turn() === "w" ? "White" : "Black";
  const prompt =
    `Position FEN: ${chess.fen()}\n` +
    `You are playing ${side}. Legal moves (UCI): ${legalUci.join(", ")}\n` +
    `Pick the strongest legal move. Reply with ONLY that move in UCI notation (example: e2e4).`;
  const ctrl = new AbortController();
  const timer = setTimeout(() => ctrl.abort(), 60000);
  try {
    const res = await fetch(`${KILO_BASE}/chat/completions`, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      signal: ctrl.signal,
      body: JSON.stringify({
        model,
        messages: [
          { role: "system", content: "You are a strong chess player. Reply with exactly one legal move in UCI notation and nothing else." },
          { role: "user", content: prompt },
        ],
        max_tokens: 4096,
        stream: false,
      }),
    });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const j = await res.json();
    const choice = j && j.choices && j.choices[0];
    const msg = (choice && choice.message) || {};
    let text = typeof msg.content === "string" ? msg.content : "";
    if (Array.isArray(msg.content)) text = msg.content.map((c) => (c && c.text) || "").join(" ");
    if (msg.tool_calls) {
      for (const tc of msg.tool_calls) {
        const arg = tc && tc.function && tc.function.arguments;
        if (arg) text += " " + (typeof arg === "string" ? arg : JSON.stringify(arg));
      }
    }
    const cand = extractKiloMove(text, legalUci);
    if (!cand) {
      const fr = choice && choice.finish_reason;
      throw new Error(fr === "length" ? "reply hit the token limit while reasoning" : "reply had no legal move");
    }
    return cand;
  } finally {
    clearTimeout(timer);
  }
}

async function playFallbackMove(gen, fen, reason) {
  let played = false;
  if (await ensureEngine()) {
    if (gen !== state.gen || state.gameOver || chess.fen() !== fen) return false;
    try {
      const res = await engine.bestMove(fen, { movetime: 600, timeoutMs: 5000 });
      if (gen === state.gen && !state.gameOver && chess.fen() === fen && res.uci && applyUci(res.uci)) {
        state.busy = false;
        setChat(`${reason} — Stockfish stepped in.`);
        afterMove(false);
        played = true;
      }
    } catch {
      /* fall through */
    }
  }
  if (played) return true;
  if (gen !== state.gen || state.gameOver || chess.fen() !== fen) return false;
  const fallback = randomLegalUci();
  state.busy = false;
  if (fallback && applyUci(fallback)) {
    setChat(`${reason} — a random legal move was played.`);
    afterMove(false);
    return true;
  }
  return false;
}

async function runKiloTurn() {
  if (state.gameOver || state.busy || state.mode !== "kilo") return;
  if (chess.turn() === state.kiloSide) return;
  const gen = state.gen;
  let model = state.kiloModel;
  if (!model) {
    await loadKiloModels();
    if (gen !== state.gen || state.gameOver || state.mode !== "kilo") return;
    model = state.kiloModel;
    if (!model) {
      const fen = chess.fen();
      state.busy = true;
      setStatus("No Kilo free model available — trying Stockfish.", "warn");
      const played = await playFallbackMove(gen, fen, "Kilo unavailable");
      if (!played && gen === state.gen && !state.gameOver) {
        state.busy = false;
        renderAll();
        setStatus("No Kilo free model available — try ↻ or pick a bot.", "err");
      }
      return;
    }
  }
  const fen = chess.fen();
  state.busy = true;
  setStatus(`Kilo (${model}) is thinking…`, "warn");
  try {
    const uci = await kiloMove(model);
    if (gen !== state.gen || state.gameOver || chess.fen() !== fen) return;
    state.busy = false;
    if (applyUci(uci)) {
      setChat(`Kilo · ${model}: ${uci}`);
      afterMove(false);
      return;
    }
    setStatus("Kilo returned an illegal move.", "err");
    renderAll();
  } catch (err) {
    if (gen !== state.gen || state.gameOver || chess.fen() !== fen) return;
    setStatus(`Kilo failed: ${err.message} — trying Stockfish.`, "warn");
    const played = await playFallbackMove(gen, fen, "Kilo unavailable");
    if (!played && gen === state.gen && !state.gameOver) {
      state.busy = false;
      renderAll();
      setStatus(`Kilo failed: ${err.message}`, "err");
    }
  }
}

function randomLegalUci() {
  const moves = chess.moves({ verbose: true });
  if (!moves.length) return null;
  const m = moves[Math.floor(Math.random() * moves.length)];
  return moveToUci(m);
}

const PIECE_VALUE = { p: 1, n: 3, b: 3, r: 5, q: 9, k: 0 };
function materialFor(color) {
  let score = 0;
  for (const row of chess.board()) {
    for (const p of row) {
      if (!p) continue;
      const v = PIECE_VALUE[p.type] || 0;
      score += p.color === color ? v : -v;
    }
  }
  return score;
}
// Deliberate blunder: score every legal move by the material left after the
// opponent's best immediate capture (and avoid accidentally mating when told
// to blunder). alwaysWorst is Fib's whole personality; weaker ladder bots
// pick randomly from the bottom third.
function blunderMoveUci(alwaysWorst = false) {
  const legal = chess.moves({ verbose: true });
  if (!legal.length) return null;
  const me = chess.turn();
  const scored = [];
  for (const m of legal) {
    let moved = false;
    try {
      const played = chess.move({ from: m.from, to: m.to, ...(m.promotion ? { promotion: m.promotion } : {}) });
      if (!played) continue;
      moved = true;
      let score = materialFor(me);
      if (chess.isCheckmate()) {
        score += 1000;
      } else {
        let bestCapture = 0;
        for (const r of chess.moves({ verbose: true })) {
          let v = r.captured ? PIECE_VALUE[r.captured] || 0 : 0;
          if (r.flags && r.flags.includes("e") && !v) v = 1;
          if (v > bestCapture) bestCapture = v;
        }
        score -= bestCapture;
      }
      scored.push({ score, uci: moveToUci(m) });
    } catch {
      /* skip malformed simulation */
    } finally {
      if (moved) chess.undo();
    }
  }
  if (!scored.length) return null;
  scored.sort((a, b) => a.score - b.score);
  if (alwaysWorst) {
    const worst = scored.filter((x) => x.score === scored[0].score);
    return worst[Math.floor(Math.random() * worst.length)].uci;
  }
  const pool = scored.slice(0, Math.max(1, Math.ceil(scored.length / 3)));
  return pool[Math.floor(Math.random() * pool.length)].uci;
}

async function chooseBotMove(bot) {
  const book = bookMove(bot);
  if (book) return book;
  const legal = chess.moves({ verbose: true });
  if (!legal.length) return null;
  if (bot.random) return blunderMoveUci(true) || randomLegalUci();
  if (bot.blunderPct > 0 && Math.random() * 100 < bot.blunderPct) {
    return blunderMoveUci(false) || randomLegalUci();
  }
  if (await ensureEngine()) {
    try {
      const res = await engine.bestMove(chess.fen(), {
        depth: bot.depth || 0,
        movetime: bot.moveTimeMs || (bot.depth ? 0 : 300),
        timeoutMs: Math.min(7000, Math.max(3000, (bot.moveTimeMs || 300) + 2500)),
        eloLimit: bot.eloLimit,
        elo: bot.elo,
        skill: bot.skill,
        threads: bot.threads || 1,
        hashMb: bot.hashMb || 16,
      });
      if (res.uci) {
        const mv = uciToMove(res.uci);
        if (findLegal(mv.from, mv.to, mv.promotion)) return res.uci;
      }
    } catch (err) {
      console.error(err);
    }
  }
  return moveToUci(legal[Math.floor(Math.random() * legal.length)]);
}

function speakBot(bot, kind = "own") {
  if (!bot || Math.random() * 100 > bot.chatPct) return;
  let line = "";
  if (kind === "own" && bot.ownChats && bot.ownChats.length) {
    line = bot.ownChats[Math.floor(Math.random() * bot.ownChats.length)];
  } else if (kind === "react" && bot.reactions && bot.reactions.length) {
    line = bot.reactions[Math.floor(Math.random() * bot.reactions.length)];
  } else if (kind === "win") line = bot.winLine || "";
  else if (kind === "lose") line = bot.loseLine || "";
  else if (kind === "draw") line = bot.drawLine || "";
  if (line) {
    setChat(`${bot.name}: “${line}”`);
    clearTimeout(state.chatTimer);
    state.chatTimer = setTimeout(() => setChat(""), 6000);
  }
}

function clearAnnotations() {
  state.arrows = [];
  state.highlights.clear();
}

function boardPoint(sq) {
  if (!sq || sq.length < 2) return null;
  const f = FILES.indexOf(sq[0]);
  const rank = Number(sq[1]) - 1;
  if (f < 0 || rank < 0 || rank > 7) return null;
  const c = state.orientation === "w" ? f : 7 - f;
  const r = state.orientation === "w" ? 7 - rank : rank;
  return { x: c + 0.5, y: r + 0.5 };
}

function renderArrows() {
  const svg = $("#board-arrows");
  if (!svg) return;
  const colors = { yellow: "#f6f669", red: "#ef4444", blue: "#3b82f6", green: "#22c55e" };
  let out = "";
  const arrows = state.hint ? [...state.arrows, { ...state.hint, color: "green" }] : state.arrows;
  for (const a of arrows) {
    const p1 = boardPoint(a.from);
    const p2 = boardPoint(a.to);
    if (!p1 || !p2) continue;
    const dx = p2.x - p1.x;
    const dy = p2.y - p1.y;
    const len = Math.hypot(dx, dy);
    if (len < 0.1) continue;
    const ux = dx / len;
    const uy = dy / len;
    const x1 = p1.x + ux * 0.22;
    const y1 = p1.y + uy * 0.22;
    const x2 = p2.x - ux * 0.3;
    const y2 = p2.y - uy * 0.3;
    const bx = x2 - ux * 0.3;
    const by = y2 - uy * 0.3;
    const px = -uy;
    const py = ux;
    const h1x = bx + px * 0.24;
    const h1y = by + py * 0.24;
    const h2x = bx - px * 0.24;
    const h2y = by - py * 0.24;
    const col = colors[a.color] || colors.yellow;
    out += `<line x1="${x1}" y1="${y1}" x2="${bx}" y2="${by}" stroke="${col}" stroke-width="0.14" stroke-linecap="round" opacity="0.86"/><polygon points="${x2},${y2} ${h1x},${h1y} ${h2x},${h2y}" fill="${col}" opacity="0.92"/>`;
  }
  svg.innerHTML = out;
}

function renderBoard() {
  const board = $("#board");
  const previewing = state.viewPly !== null;
  const b = shownBoard();
  const hidePieces = state.mode === "blind" && !state.gameOver;
  $("#board-wrap").classList.toggle("hidden-mode", hidePieces);
  $("#board-wrap").classList.toggle("previewing", previewing);
  const evalbar = $("#evalbar");
  if (evalbar) evalbar.classList.toggle("flipped", state.orientation === "b");
  // legal targets from selected piece
  let targets = [];
  if (state.selected && !previewing) {
    targets = b.moves({ verbose: true }).filter((m) => m.from === state.selected);
  }
  const checkedKing = b.inCheck() ? findKing(b.turn(), b) : null;
  const hist = chess.history({ verbose: true });
  const shownLast = previewing
    ? (state.viewPly > 0 ? { from: hist[state.viewPly - 1].from, to: hist[state.viewPly - 1].to } : null)
    : state.lastMove;
  const rows = state.orientation === "w" ? [7, 6, 5, 4, 3, 2, 1, 0] : [0, 1, 2, 3, 4, 5, 6, 7];
  const cols = state.orientation === "w" ? [0, 1, 2, 3, 4, 5, 6, 7] : [7, 6, 5, 4, 3, 2, 1, 0];
  board.innerHTML = "";
  for (const r of rows) {
    for (const c of cols) {
      const sq = FILES[c] + (r + 1);
      const piece = b.get(sq);
      const div = document.createElement("div");
      div.className = "sq " + ((r + c) % 2 === 0 ? "dark" : "light");
      div.dataset.square = sq;
      div.setAttribute("role", "gridcell");
      div.setAttribute("aria-label", sq + (piece ? ` ${piece.color === "w" ? "white" : "black"} ${piece.type}` : ""));
      if (!hidePieces) {
        if (state.settings.showLast && shownLast && (shownLast.from === sq || shownLast.to === sq)) div.classList.add("last");
        if (state.selected === sq) div.classList.add("sel");
        const target = targets.find((m) => m.to === sq);
        if (target) {
          if (state.settings.showLegal) {
            div.classList.add("legal");
            if (piece || target.flags.includes("e")) div.classList.add("capture");
          }
        }
        if (checkedKing === sq) div.classList.add("check");
        if (!previewing && state.hint && (state.hint.from === sq || state.hint.to === sq)) div.classList.add("hint");
        if (state.highlights.has(sq)) div.classList.add("annot");
      }
      if (piece) {
        const img = document.createElement("img");
        img.className = "piece " + piece.color;
        img.src = `vendor/pieces/${piece.color}${piece.type.toUpperCase()}.svg`;
        img.alt = `${piece.color === "w" ? "White" : "Black"} ${piece.type}`;
        img.draggable = false;
        div.appendChild(img);
      }
      if (state.settings.showCoords) {
        if (c === (state.orientation === "w" ? 0 : 7)) {
          const co = document.createElement("span");
          co.className = "coord";
          co.textContent = r + 1;
          div.appendChild(co);
        }
        if (r === (state.orientation === "w" ? 0 : 7)) {
          const cf = document.createElement("span");
          cf.className = "coord file";
          cf.textContent = FILES[c];
          div.appendChild(cf);
        }
      }
      div.addEventListener("click", () => onSquareClick(sq));
      board.appendChild(div);
    }
  }
  renderMoves();
  renderStatus();
  updatePlayerBars();
  renderArrows();
  renderClocks();
  if (hidePieces) $("#board-arrows").innerHTML = "";
}

const CAP_VALUE = { p: 1, n: 3, b: 3, r: 5, q: 9 };
const CAP_GLYPH = {
  w: { q: "♕", r: "♖", b: "♗", n: "♘", p: "♙" },
  b: { q: "♛", r: "♜", b: "♝", n: "♞", p: "♟" },
};

function sideLabel(color) {
  const sideName = color === "w" ? "White" : "Black";
  if (state.mode === "battle") return `${botAt(color === "w" ? state.battleWhite : state.battleBlack).name} · ${sideName}`;
  if (state.mode === "kilo") {
    if (color === state.kiloSide) return `You · ${sideName}`;
    return `Kilo${state.kiloModel ? " · " + state.kiloModel : ""} · ${sideName}`;
  }
  if (state.mode === "bot" || state.mode === "blind") {
    if (color === state.humanSide) return `You · ${sideName}`;
    return `${botAt(state.botIdx).name} · ${sideName}`;
  }
  if (state.mode === "puzzle") return `${color === "w" ? "You" : "Opponent"} · ${sideName}`;
  return `${sideName} player`;
}

function updatePlayerBars() {
  // Use move history's captured field so promotions never look like captures.
  const previewing = state.viewPly !== null;
  const b = shownBoard();
  const captured = { w: [], b: [] };
  const values = { w: 0, b: 0 };
  for (const m of b.history({ verbose: true })) {
    if (!m.captured) continue;
    const by = m.color;
    const victim = by === "w" ? "b" : "w";
    captured[by].push(CAP_GLYPH[victim][m.captured]);
    values[by] += CAP_VALUE[m.captured] || 0;
  }
  const topColor = state.orientation === "w" ? "b" : "w";
  const bottomColor = state.orientation === "w" ? "w" : "b";
  const blindHide = state.mode === "blind" && !state.gameOver;
  const fill = (color, top) => {
    const bar = $(top ? "#player-top" : "#player-bottom");
    const label = sideLabel(color);
    const [who, ...rest] = label.split(" · ");
    bar.querySelector(".who").textContent = who;
    const meta = [
      rest.join(" · "),
      previewing ? "reviewing" : state.gameOver ? "" : b.turn() === color ? "to move" : "",
    ].filter(Boolean).join(" · ");
    bar.querySelector(".meta").textContent = meta;
    bar.classList.toggle("active", !previewing && !state.gameOver && b.turn() === color);
    const cap = top ? $("#captured-top") : $("#captured-bottom");
    const diff = values[color] - values[color === "w" ? "b" : "w"];
    cap.innerHTML =
      (blindHide ? "" : captured[color].join(" ")) +
      (diff > 0 && !blindHide ? `<span class="adv">+${diff}</span>` : "");
  };
  fill(topColor, true);
  fill(bottomColor, false);
  renderClocks();
}

function findKing(color, board = chess) {
  for (let r = 0; r < 8; r++) {
    for (let c = 0; c < 8; c++) {
      const sq = FILES[c] + (r + 1);
      const p = board.get(sq);
      if (p && p.type === "k" && p.color === color) return sq;
    }
  }
  return null;
}

function renderMoves() {
  const hist = chess.history({ verbose: true });
  const sans = hist.map((m) => m.san);
  const box = $("#moves");
  box.innerHTML = "";
  const reviewed = state.reviewCache && state.reviewCache.key === reviewKey() ? state.reviewCache.data : null;
  const displayedPly = state.viewPly === null ? hist.length - 1 : state.viewPly - 1;
  if (!sans.length) {
    const empty = document.createElement("span");
    empty.className = "empty";
    empty.textContent = "No moves yet — click or drag a piece to start.";
    box.appendChild(empty);
    return;
  }
  const makePly = (i) => {
    if (i >= sans.length) {
      const filler = document.createElement("span");
      filler.className = "ply";
      return filler;
    }
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "ply" + (i === displayedPly ? " cur" : "");
    btn.dataset.ply = String(i);
    btn.title = `View position after ${sans[i]} (${i % 2 === 0 ? "White" : "Black"})`;
    btn.setAttribute("aria-label", `View move ${i + 1}: ${sans[i]}`);
    const label = document.createElement("span");
    label.textContent = sans[i];
    btn.appendChild(label);
    if (reviewed && reviewed.plies && reviewed.plies[i]) {
      const p = reviewed.plies[i];
      const glyph = COACH_GLYPHS[p.verdict];
      if (glyph) {
        const v = document.createElement("i");
        v.className = "mv-verdict " + p.verdict.toLowerCase();
        v.textContent = glyph;
        v.title = p.verdict;
        btn.appendChild(v);
      }
    }
    btn.addEventListener("click", () => {
      goToPly(i + 1 >= sans.length ? null : i + 1);
    });
    return btn;
  };
  for (let i = 0; i < sans.length; i += 2) {
    const num = document.createElement("span");
    num.className = "num";
    num.textContent = `${i / 2 + 1}.`;
    box.appendChild(num);
    box.appendChild(makePly(i));
    box.appendChild(makePly(i + 1));
  }
  const cur = box.querySelector(".ply.cur");
  if (cur && cur.scrollIntoView) cur.scrollIntoView({ block: "nearest" });
  const nav = $("#move-nav");
  if (nav) {
    nav.querySelectorAll("button").forEach((btn) => {
      const action = btn.dataset.moveNav;
      if (action === "first") btn.disabled = false;
      else if (action === "prev") btn.disabled = state.viewPly === 0;
      else if (action === "next" || action === "live" || action === "last") btn.disabled = state.viewPly === null;
    });
  }
}

function renderStatus() {
  const turn = chess.turn() === "w" ? "White" : "Black";
  const modeName =
    state.mode === "pvp" ? "Pass & Play" :
    state.mode === "bot" ? "VS Bot" :
    state.mode === "blind" ? "Blindfold" :
    state.mode === "battle" ? "Battle" :
    state.mode === "kilo" ? "Kilo AI" :
    state.mode === "learn" ? "Learn" : "Puzzles";
  $("#mode-pill").textContent = modeName;
  const puzzleMode = state.mode === "puzzle";
  const learnMode = state.mode === "learn";
  document.body.classList.toggle("puzzle-mode", puzzleMode);
  document.body.classList.toggle("learn-mode", learnMode);
  document.body.classList.toggle("battle-mode", state.mode === "battle");
  const mobileNew = $('#mobile-bar button[data-proxy="#btn-new"]');
  if (mobileNew) {
    const label = mobileNew.querySelector("span");
    if (label) label.textContent = puzzleMode ? "Next" : learnMode ? "Next" : "New";
    mobileNew.title = puzzleMode ? "Next puzzle" : learnMode ? "Next challenge" : "New game";
    mobileNew.setAttribute("aria-label", puzzleMode ? "Next puzzle" : learnMode ? "Next challenge" : "New game");
  }
  const pageTitle = $("#page-title");
  if (pageTitle) pageTitle.textContent = state.mode === "puzzle" || state.mode === "learn" || state.mode === "blind" ? "Train" : "Play";
  const pageSub = $("#page-sub");
  if (pageSub) pageSub.textContent = modeName;
  const panelTitle = $("#panel-title");
  if (panelTitle) panelTitle.textContent = modeName === "Pass & Play" ? "Game" : modeName;
  $("#turn-pill").textContent = state.gameOver ? "Game over" : `${turn} to move`;
  const opening = currentOpening();
  const openingPill = $("#opening-pill");
  if (openingPill) {
    openingPill.textContent = opening ? `Opening: ${opening}` : "";
    openingPill.style.display = opening ? "inline-flex" : "none";
  }
  const botText = botNameFor(state.mode);
  $("#bot-pill").textContent = botText;
  $("#bot-pill").style.display = botText ? "inline-flex" : "none";
  const showRow = (id, on) => {
    const el = $(id);
    if (el) el.style.display = on ? "flex" : "none";
  };
  showRow("#time-row", CLOCK_MODES.has(state.mode));
  showRow("#bot-row", state.mode === "bot" || state.mode === "blind");
  showRow("#battle-row", state.mode === "battle");
  showRow("#puzzle-row", state.mode === "puzzle");
  showRow("#kilo-row", state.mode === "kilo");
  showRow("#learn-row", state.mode === "learn");
  $("#kilo-status").textContent =
    state.kiloLoadState === "loading" ? "loading models…" :
    state.kiloLoadState === "error" ? "models unavailable" :
    state.kiloModels.length ? `${state.kiloModels.length} free` : "no free models";
  if (state.mode === "puzzle") {
    const p = PUZZLES[state.puzzleIdx];
    $("#puzzle-info").textContent = `${p ? p.tier : ""} · ${state.puzzleSolved.has(state.puzzleIdx) ? "solved" : "unsolved"} · ${state.puzzleSolved.size}/${PUZZLES.length} solved`;
  }
  if (state.mode === "learn") {
    const c = CHALLENGES[state.learnIdx];
    const info = $("#learn-info");
    if (info) info.textContent = `${c ? c.track : ""} · ${state.learnSolved.has(state.learnIdx) ? "solved" : "unsolved"} · ${state.learnSolved.size}/${CHALLENGES.length} solved`;
  }
  if (!state.gameOver) {
    if (state.viewPly !== null) {
      const total = chess.history().length;
      setStatus(`Reviewing move ${state.viewPly} of ${total} — press End or click Live to return.`, "warn");
    } else if (state.mode === "battle" && !state.battleRunning) {
      setStatus("Battle: pick two opponents and press Start battle.", "warn");
    } else if (chess.inCheck()) {
      setStatus(`${turn} is in check!`, "warn");
    } else {
      const busyText =
        state.mode === "puzzle" || state.mode === "learn" ? "Opponent replies…" :
        state.mode === "kilo" && state.kiloModel ? `Kilo (${state.kiloModel}) is thinking…` :
        "Opponent is thinking…";
      setStatus(
        state.busy ? busyText : isHumanTurn() ? `${turn} to move` : `${turn} to move — waiting for opponent`,
        state.busy ? "warn" : ""
      );
    }
  }
  // Busy-state transitions call renderStatus() alone; resync the controls
  // (and their mobile proxies) so Undo never looks enabled when it's blocked.
  const undoBtn = $("#btn-undo");
  if (undoBtn) undoBtn.disabled = !canUndoMove();
  syncPuzzlePoints();
  const redoBtn = $("#btn-redo");
  if (redoBtn) redoBtn.disabled = state.redo.length === 0 || state.mode === "battle" || state.mode === "puzzle" || state.mode === "learn" || state.busy;
  syncMobileBar();
}

function canUndoMove() {
  if (state.mode === "battle" || state.busy || state.gameOver) return false;
  if (state.mode === "puzzle") return !state.gameOver && state.puzzleStep > 0;
  if (state.mode === "learn") return false;
  const hc = humanColorFor();
  if (hc) return chess.history({ verbose: true }).some((m) => m.color === hc);
  return chess.history().length > 0;
}

function syncReviewButtons() {
  const locked = state.reviewBusy;
  for (const sel of ["#btn-review", "#btn-review2"]) {
    const b = $(sel);
    if (b) b.disabled = locked || state.mode === "battle" &&!!state.battleRunning;
  }
  syncAnalysisButtons();
}
function syncAnalysisButtons() {
  const locked = state.hintBusy || state.analyseBusy || state.reviewBusy;
  $("#btn-hint").disabled = locked || state.gameOver || state.mode === "battle" || ((state.mode === "puzzle" || state.mode === "learn") && state.busy);
  $("#btn-analyse").disabled = locked || state.mode === "battle";
  syncMobileBar();
}

function syncMobileBar() {
  $$("#mobile-bar button[data-proxy]").forEach((btn) => {
    const target = $(btn.dataset.proxy);
    if (target) btn.disabled = target.disabled;
  });
}

function renderAll() {
  updateModeHelp();
  renderBoard();
  $("#btn-undo").disabled = !canUndoMove();
  $("#btn-redo").disabled = state.redo.length === 0 || state.mode === "battle" || state.mode === "puzzle" || state.mode === "learn" || state.busy;
  $("#btn-resign").disabled = state.gameOver || state.mode === "battle" || state.mode === "puzzle" || state.mode === "learn";
  syncCoachUI();
  syncAnalysisButtons();
  $("#btn-battle").disabled = state.mode !== "battle" || state.battleRunning;
  $("#battle-white").disabled = state.mode === "battle" && state.battleRunning;
  $("#battle-black").disabled = state.mode === "battle" && state.battleRunning;
  syncMobileBar();
  syncReviewButtons();
  updateEngineBadge();
}

let overlayReturnFocus = null;
let overlayOnClose = null;
const FOCUSABLE_SEL =
  'button:not([disabled]), [href], input:not([disabled]), select:not([disabled]), textarea:not([disabled]), [tabindex]:not([tabindex="-1"])';
function setOverlay(html, onMount, cls, onClose) {
  const ov = $("#overlay");
  const modal = $("#modal");
  if (!ov.classList.contains("show")) overlayReturnFocus = document.activeElement;
  overlayOnClose = typeof onClose === "function" ? onClose : null;
  modal.className = cls ? `modal ${cls}` : "modal";
  modal.innerHTML = html;
  modal.setAttribute("role", "dialog");
  modal.setAttribute("aria-modal", "true");
  modal.tabIndex = -1;
  ov.classList.add("show");
  document.body.classList.add("modal-open");
  if (onMount) onMount(modal);
  const first = modal.querySelector(FOCUSABLE_SEL);
  (first || modal).focus({ preventScroll: true });
}
function closeOverlay() {
  $("#overlay").classList.remove("show");
  document.body.classList.remove("modal-open");
  $("#modal").innerHTML = "";
  const onClose = overlayOnClose;
  overlayOnClose = null;
  if (onClose) onClose();
  const back = overlayReturnFocus;
  overlayReturnFocus = null;
  if (back && typeof back.focus === "function" && document.contains(back)) {
    back.focus({ preventScroll: true });
  }
}

function autoScoreHtml(data) {
  return `<div class="auto-score w"><span class="rp-label">White</span><strong>${data.wa.toFixed(1)}%</strong><small>accuracy</small></div>
    <div class="auto-score b"><span class="rp-label">Black</span><strong>${data.ba.toFixed(1)}%</strong><small>accuracy</small></div>
    <p class="auto-score-note">${escHtml(data.coach)}</p>`;
}

function showGameOver(title, detail) {
  const canReview = state.mode !== "puzzle" && state.mode !== "learn" && chess.history().length > 0;
  const key = canReview ? reviewKey() : "";
  const cached = canReview && state.reviewCache && state.reviewCache.key === key ? state.reviewCache.data : null;
  const autoOn = canReview && state.settings.autoAnalyse;
  setOverlay(
    `<div class="result-head neutral">
       <span class="result-kicker">${state.mode === "puzzle" ? "Puzzle" : state.mode === "learn" ? "Learn" : "Game over"}</span>
       <h2>${title}</h2>
       <p>${detail || ""}</p>
     </div>
     <div class="result-body">
       ${canReview ? `<div class="auto-review${cached ? " done" : ""}" id="auto-review-box">
          <div class="auto-review-head"><h3>Auto analysis</h3><span id="auto-review-status">${cached ? "Analysis complete" : autoOn ? "Starting Stockfish…" : "Off — enable in settings"}</span></div>
          ${autoOn ? `<div class="progress"><i id="auto-review-fill" style="width:${cached ? 100 : 0}%"></i></div>` : ""}
          <div class="auto-scores" id="auto-review-scores">${cached ? autoScoreHtml(cached) : ""}</div>
        </div>` : ""}
       <div class="result-actions">
         ${canReview ? `<button id="ov-review" class="primary" type="button"${autoOn && !cached ? " disabled" : ""}>Game Review</button>` : ""}
         <button id="ov-new" class="secondary" type="button">${state.mode === "puzzle" ? "Next puzzle" : state.mode === "learn" ? "Next challenge" : "New game"}</button>
         <button id="ov-close" class="ghost" type="button">Review board</button>
       </div>
     </div>`,
    (modal) => {
      modal.querySelector("#ov-new").onclick = () => {
        closeOverlay();
        if (state.mode === "puzzle") startNextPuzzle();
        else if (state.mode === "learn") startNextLearn();
        else newGame();
      };
      modal.querySelector("#ov-close").onclick = closeOverlay;
      const reviewBtn = modal.querySelector("#ov-review");
      if (reviewBtn) reviewBtn.onclick = () => {
        const cache = state.reviewCache && state.reviewCache.key === reviewKey() ? state.reviewCache.data : null;
        if (cache) showReviewModal(cache);
        else runGameReview();
      };
    },
    "modal-result"
  );
  if (autoOn && !cached) autoReviewAfterGame(state.gen);
}

function checkGameOver() {
  if (state.gameOver) return;
  if (chess.isCheckmate()) {
    const winner = chess.turn() === "w" ? "Black" : "White";
    finishGame(`Checkmate — ${winner} wins!`, `${winner} delivered mate.`);
    return;
  }
  if (chess.isStalemate()) return finishGame("Draw — stalemate", "No legal moves, not in check.");
  if (chess.isInsufficientMaterial()) return finishGame("Draw — insufficient material", "Neither side can mate.");
  if (chess.isThreefoldRepetition()) return finishGame("Draw — threefold repetition", "The same position occurred three times.");
  if (chess.isDraw()) return finishGame("Draw", "The game is drawn.");
}

function finishGame(title, detail) {
  state.gen += 1;
  state.gameOver = true;
  state.resultStatus = { text: title, kind: title.includes("wins") ? "ok" : "warn" };
  state.busy = false;
  state.battleRunning = false;
  stopClock();
  renderAll();
  setStatus(title, title.includes("wins") ? "ok" : "warn");
  // final bot chat line
  if (state.mode === "bot" || state.mode === "blind") {
    const bot = botAt(state.botIdx);
    const winner = chess.isCheckmate() ? (chess.turn() === "w" ? "b" : "w") : null;
    if (winner === state.humanSide) speakBot(bot, "lose");
    else if (winner) speakBot(bot, "win");
    else speakBot(bot, "draw");
  }
  if (state.mode !== "puzzle") showGameOver(title, detail);
}

function resetAnalysis(msg = "Press Analyse or Hint to call Stockfish.") {
  cancelAutoAnalyse();
  state.hint = null;
  state.evalScore = null;
  $("#eval-fill").style.height = "50%";
  const label = $("#eval-label");
  if (label) label.textContent = "0.00";
  $("#engine-line").textContent = msg;
}

// ── automatic analysis (live eval + post-game review) ────────────────────
function cancelAutoAnalyse() {
  clearTimeout(state.autoTimer);
  state.autoTimer = 0;
  state.autoToken += 1;
}
function canAutoAnalyse() {
  if (!state.settings.autoAnalyse || state.gameOver || state.busy) return false;
  if (!["pvp", "bot", "kilo"].includes(state.mode)) return false;
  if (state.mode === "bot" && chess.turn() !== state.humanSide) return false;
  if (state.mode === "kilo" && chess.turn() !== state.kiloSide) return false;
  return true;
}
function scheduleAutoAnalyse(delay = 260) {
  cancelAutoAnalyse();
  if (!canAutoAnalyse()) return;
  const gen = state.gen;
  const token = state.autoToken;
  if (!state.hintBusy && !state.analyseBusy && !state.reviewBusy) {
    const line = $("#engine-line");
    if (line) line.textContent = "Evaluating position…";
  }
  state.autoTimer = setTimeout(() => {
    state.autoTimer = 0;
    runAutoAnalyse(gen, token);
  }, delay);
}
async function runAutoAnalyse(gen, token) {
  if (token !== state.autoToken || gen !== state.gen) return;
  if (!canAutoAnalyse()) return;
  if (state.hintBusy || state.analyseBusy || state.reviewBusy) {
    state.autoTimer = setTimeout(() => runAutoAnalyse(gen, token), 400);
    return;
  }
  const fen = chess.fen();
  const turnSide = fen.split(" ")[1] === "w" ? "w" : "b";
  const side = turnSide === "w" ? "White" : "Black";
  try {
    const ok = await ensureEngine();
    if (token !== state.autoToken || gen !== state.gen || chess.fen() !== fen) return;
    if (!ok) {
      $("#engine-line").textContent = "Stockfish is unavailable in this browser.";
      return;
    }
    const res = await engine.bestMove(fen, {
      movetime: 450,
      timeoutMs: 5000,
      onEval: (score) => {
        if (token !== state.autoToken || gen !== state.gen || chess.fen() !== fen) return;
        const live = evalReading(score, turnSide);
        $("#eval-fill").style.height = `${live.pct}%`;
        const label = $("#eval-label");
        if (label) label.textContent = live.text;
        const lean = live.pct > 50 ? "White better" : live.pct < 50 ? "Black better" : "level";
        $("#engine-line").textContent = `Eval: ${live.text} (${side} to move) · ${lean}…`;
      },
    });
    if (token !== state.autoToken || gen !== state.gen || chess.fen() !== fen) return;
    state.evalScore = res.evalScore;
    const reading = evalReading(res.evalScore, turnSide);
    const mv = res.uci ? uciToMove(res.uci) : null;
    let san = res.uci || "—";
    if (mv) {
      const legal = findLegal(mv.from, mv.to, mv.promotion);
      if (legal) san = legal.san;
    }
    $("#engine-line").textContent = `Eval: ${reading.text} (${side} to move)\nBest move: ${san}`;
    $("#eval-fill").style.height = `${reading.pct}%`;
    const label = $("#eval-label");
    if (label) label.textContent = reading.text;
  } catch (err) {
    if (token === state.autoToken && gen === state.gen) {
      $("#engine-line").textContent = "Auto analysis failed: " + err.message;
    }
  }
}

function afterMove(byHuman) {
  state.selected = null;
  state.hint = null;
  state.viewPly = null;
  state.coachBest = null;
  clearAnnotations();
  const hist = chess.history({ verbose: true });
  const last = hist[hist.length - 1];
  const castle = last && (last.flags.includes("k") || last.flags.includes("q"));
  playSound(
    chess.isCheckmate() || chess.isDraw()
      ? "end"
      : chess.inCheck()
      ? "check"
      : last && last.promotion
      ? "promote"
      : castle
      ? "castle"
      : last && last.captured
      ? "capture"
      : "move"
  );
  resetAnalysis(state.settings.autoAnalyse ? "Evaluating position…" : "Position changed — press Analyse for a fresh evaluation.");
  if (state.mode === "pvp" && state.settings.rotateOnMove && !chess.isGameOver()) {
    state.orientation = chess.turn();
  }
  if (state.mode === "puzzle") {
    state.selected = null;
    renderAll();
    puzzleAdvance();
    return;
  }
  if (state.mode === "learn") {
    state.selected = null;
    renderAll();
    learnAdvance();
    return;
  }
  renderAll();
  const coachNow =
    state.settings.coach &&
    byHuman &&
    (state.mode === "pvp" || state.mode === "bot" || state.mode === "blind" || state.mode === "kilo");
  checkGameOver();
  if (byHuman && (state.mode === "bot" || state.mode === "blind")) speakBot(botAt(state.botIdx), "react");
  if (coachNow) coachReviewLastMove();
  if (state.gameOver) return;
  scheduleAutoAnalyse();
  scheduleTurn();
}

function scheduleTurn() {
  if (state.gameOver || state.busy) return;
  if (state.mode === "battle") {
    if (state.battleRunning) setTimeout(runBattleTurn, 350);
    return;
  }
  if (state.mode === "puzzle" || state.mode === "learn") return;
  if ((state.mode === "bot" || state.mode === "blind") && chess.turn() !== state.humanSide) {
    setTimeout(runBotTurn, 220);
  }
  if (state.mode === "kilo" && chess.turn() !== state.kiloSide) {
    setTimeout(runKiloTurn, 220);
  }
}

async function runBotTurn() {
  if (state.mode !== "bot" && state.mode !== "blind") return;
  if (state.gameOver || state.busy) return;
  if (chess.turn() === state.humanSide) return;
  const gen = state.gen;
  state.busy = true;
  renderStatus();
  const bot = botAt(state.botIdx);
  const uci = await chooseBotMove(bot);
  if (gen !== state.gen) return;
  state.busy = false;
  if (!uci || state.gameOver) return;
  if (applyUci(uci)) {
    speakBot(bot, "own");
    afterMove(false);
  }
}

async function runBattleTurn() {
  if (state.mode !== "battle") return;
  if (state.gameOver || state.busy || !state.battleRunning) return;
  const gen = state.gen;
  state.busy = true;
  renderStatus();
  const idx = chess.turn() === "w" ? state.battleWhite : state.battleBlack;
  const bot = botAt(idx);
  const uci = await chooseBotMove(bot);
  if (gen !== state.gen) return;
  state.busy = false;
  if (!uci || state.gameOver) return;
  if (applyUci(uci)) {
    speakBot(bot, "own");
    afterMove(false);
  }
}

function applyUci(uci) {
  const mv = uciToMove(uci);
  if (!mv) return false;
  const legal = findLegal(mv.from, mv.to, mv.promotion);
  if (!legal) return false;
  try {
    const promotion = mv.promotion || legal.promotion || undefined;
    const m = chess.move({ from: mv.from, to: mv.to, ...(promotion ? { promotion } : {}) });
    if (!m) return false;
    state.lastMove = { from: m.from, to: m.to };
    state.redo = [];
    state.viewPly = null;
    addClockIncrement(m.color);
    return true;
  } catch {
    return false;
  }
}

function applyAndAfter(moveObj, byHuman = true) {
  const drill =
    state.mode === "puzzle" ? PUZZLES[state.puzzleIdx] :
    state.mode === "learn" ? CHALLENGES[state.learnIdx] : null;
  if (drill && byHuman) {
    const step = state.mode === "puzzle" ? state.puzzleStep : state.learnStep;
    const expected = drill.solution[step];
    const uci = moveObj.from + moveObj.to + (moveObj.promotion || "");
    if (uci !== expected) {
      state.selected = null;
      if (state.mode === "puzzle") breakPuzzleStreak();
      renderBoard();
      setStatus(state.mode === "learn" ? "Not the move — use Hint for a nudge." : "Not the solution move — try again.", "err");
      playSound("illegal");
      return false;
    }
  }
  try {
    const m = chess.move(moveObj);
    if (!m) return false;
    state.lastMove = { from: m.from, to: m.to };
    state.redo = [];
    state.viewPly = null;
    addClockIncrement(m.color);
    if (state.mode === "puzzle" && byHuman) state.puzzleStep += 1;
    if (state.mode === "learn" && byHuman) state.learnStep += 1;
    if (state.mode === "puzzle") savePuzzleSession();
    afterMove(byHuman);
    return true;
  } catch {
    setStatus("Illegal move", "err");
    return false;
  }
}

function tryMoveTo(from, to) {
  const targets = chess.moves({ verbose: true }).filter((m) => m.from === from && m.to === to);
  if (!targets.length) return false;
  if (targets.length > 1 || targets[0].promotion) {
    if (state.settings.autoQueen && targets.some((t) => t.promotion === "q")) {
      applyAndAfter({ from, to, promotion: "q" });
    } else {
      askPromotion(targets, (promo) => applyAndAfter({ from, to, promotion: promo }));
    }
  } else {
    applyAndAfter({ from, to });
  }
  return true;
}

function onSquareClick(sq) {
  if (state.viewPly !== null) {
    setStatus("Reviewing history — press End or click Live to return.", "warn");
    return;
  }
  if (state.arrows.length || state.highlights.size) {
    clearAnnotations();
    renderBoard();
    if (!isHumanTurn() || state.mode === "blind") return;
  }
  if (!isHumanTurn()) return;
  if (state.mode === "blind") return; // blindfold: use typed moves
  const piece = chess.get(sq);
  if (state.selected && tryMoveTo(state.selected, sq)) return;
  if (piece && piece.color === chess.turn()) {
    state.selected = state.selected === sq ? null : sq;
    renderBoard();
  } else {
    state.selected = null;
    renderBoard();
  }
}

function cleanupDrag() {
  if (!drag) return;
  window.removeEventListener("pointermove", onDragMove);
  window.removeEventListener("pointerup", onDragUp);
  window.removeEventListener("pointercancel", cancelDrag);
  if (drag.ghost) drag.ghost.remove();
  const el = $(`#board .sq[data-square="${drag.from}"]`);
  if (el) el.classList.remove("dragging");
  drag = null;
}

function cancelDrag() {
  const had = drag && drag.moved;
  cleanupDrag();
  if (had) renderBoard();
}

function onBoardPointerDown(e) {
  const sqEl = e.target.closest && e.target.closest(".sq");
  if (!sqEl) return;
  const square = sqEl.dataset.square;
  if (e.button === 2) {
    e.preventDefault();
    annotDraft = {
      from: square,
      color: e.ctrlKey || e.metaKey ? "red" : e.altKey ? "blue" : e.shiftKey ? "green" : "yellow",
    };
    window.addEventListener("pointerup", onAnnotUp, { once: true });
    return;
  }
  if (e.button !== 0 || state.viewPly !== null || !isHumanTurn() || state.mode === "blind" || drag) return;
  const piece = chess.get(square);
  if (!piece || piece.color !== chess.turn()) return;
  drag = { from: square, startX: e.clientX, startY: e.clientY, moved: false, ghost: null, touch: e.pointerType === "touch" };
  window.addEventListener("pointermove", onDragMove);
  window.addEventListener("pointerup", onDragUp, { once: true });
  window.addEventListener("pointercancel", cancelDrag, { once: true });
}

function onDragMove(e) {
  if (!drag) return;
  if (!drag.moved && Math.hypot(e.clientX - drag.startX, e.clientY - drag.startY) < 5) return;
  if (!drag.moved) {
    drag.moved = true;
    state.selected = drag.from;
    renderBoard();
    const el = $(`#board .sq[data-square="${drag.from}"]`);
    if (el) {
      el.classList.add("dragging");
      const piece = chess.get(drag.from);
      if (piece) {
        const size = Math.max(38, Math.round(el.getBoundingClientRect().width || 64));
        const ghost = document.createElement("div");
        ghost.className = "drag-ghost";
        ghost.style.width = size + "px";
        ghost.style.height = size + "px";
        const img = document.createElement("img");
        img.src = `vendor/pieces/${piece.color}${piece.type.toUpperCase()}.svg`;
        img.alt = "";
        ghost.appendChild(img);
        document.body.appendChild(ghost);
        drag.ghost = ghost;
      }
    }
  }
  if (drag.ghost) {
    // On touch, lift the piece above the finger so the target square stays visible.
    const lift = drag.touch ? (drag.ghost.offsetHeight || 64) * 0.6 : 0;
    drag.ghost.style.left = e.clientX + "px";
    drag.ghost.style.top = (e.clientY - lift) + "px";
  }
}

function onDragUp(e) {
  if (!drag) return;
  const d = drag;
  if (!d.moved) {
    cleanupDrag();
    return;
  }
  const targetEl = document.elementFromPoint(e.clientX, e.clientY)?.closest?.(".sq");
  const to = targetEl ? targetEl.dataset.square : null;
  cleanupDrag();
  suppressClick = true;
  setTimeout(() => {
    suppressClick = false;
  }, 0);
  if (!to || to === d.from) {
    renderBoard();
    return;
  }
  if (!tryMoveTo(d.from, to)) {
    const piece = chess.get(to);
    if (piece && piece.color === chess.turn()) state.selected = to;
    else state.selected = null;
    renderBoard();
  }
}

function onAnnotUp(e) {
  if (!annotDraft) return;
  const d = annotDraft;
  annotDraft = null;
  const targetEl = document.elementFromPoint(e.clientX, e.clientY)?.closest?.(".sq");
  const to = targetEl ? targetEl.dataset.square : null;
  if (!to) return;
  if (to === d.from) {
    if (state.highlights.has(d.from)) state.highlights.delete(d.from);
    else state.highlights.add(d.from);
    renderBoard();
    return;
  }
  const idx = state.arrows.findIndex((a) => a.from === d.from && a.to === to);
  if (idx >= 0) state.arrows.splice(idx, 1);
  else state.arrows.push({ from: d.from, to, color: d.color });
  renderArrows();
}

function askPromotion(targets, cb) {
  const choices = ["q", "r", "b", "n"].filter((p) => targets.some((t) => t.promotion === p));
  const color = chess.turn();
  setOverlay(
    `<h2>Promote pawn</h2><div class="promo">${choices
      .map((p) => `<button data-p="${p}"><img src="vendor/pieces/${color}${p.toUpperCase()}.svg" alt="${p}" width="42" height="42"></button>`)
      .join("")}</div>`,
    (modal) => {
      modal.querySelectorAll("button").forEach((b) =>
        b.addEventListener("click", () => {
          closeOverlay();
          cb(b.dataset.p);
        })
      );
    }
  );
}

// ── typed moves ──────────────────────────────────────────────────────────
function submitTypedMove() {
  if ($("#overlay").classList.contains("show")) return;
  const input = $("#move-input");
  const text = input.value.trim();
  if (!text) return;
  if (state.gameOver) {
    setStatus("Game over — start a new game.", "warn");
    return;
  }
  if (state.viewPly !== null) {
    setStatus("Reviewing history — press End or click Live to return.", "warn");
    return;
  }
  if (state.mode === "battle") {
    setStatus("Battle mode is bot vs bot — use Start battle.", "warn");
    return;
  }
  if (state.mode === "puzzle" || state.mode === "learn") {
    if (!isHumanTurn()) {
      setStatus("Wait for the opponent to move.", "warn");
      return;
    }
    let legal = null;
    const mv = uciToMove(text);
    if (mv) {
      legal = findLegal(mv.from, mv.to, mv.promotion) || findLegal(mv.from, mv.to, "q");
    } else {
      const norm = (s) => s.replace(/[+#]/g, "");
      legal = chess
        .moves({ verbose: true })
        .find((m) => m.san === text || norm(m.san) === norm(text)) || null;
    }
    if (!legal) {
      setStatus("Illegal move", "err");
      return;
    }
    const drill = state.mode === "puzzle" ? PUZZLES[state.puzzleIdx] : CHALLENGES[state.learnIdx];
    const step = state.mode === "puzzle" ? state.puzzleStep : state.learnStep;
    const uci = moveToUci(legal);
    const expected = drill.solution[step];
    if (uci !== expected) {
      if (state.mode === "puzzle") breakPuzzleStreak();
      setStatus(state.mode === "learn" ? "Not the move — use Hint for a nudge." : "Not the solution move — try again.", "err");
      return;
    }
    if (applyAndAfter(legal, true)) input.value = "";
    return;
  }
  if ((state.mode === "bot" || state.mode === "blind" || state.mode === "kilo") && !isHumanTurn()) {
    setStatus("Wait for the opponent to move.", "warn");
    return;
  }
  // UCI coordinate input (e2e4, e7e8q) — chess.move() only takes SAN.
  if (/^[a-h][1-8][a-h][1-8][qrbn]?$/i.test(text)) {
    const mv = uciToMove(text.toLowerCase());
    const legal =
      findLegal(mv.from, mv.to, mv.promotion) ||
      (mv.promotion ? null : findLegal(mv.from, mv.to, "q"));
    if (!legal) {
      setStatus(`Illegal move: ${text}`, "err");
      return;
    }
    if (applyAndAfter(legal, true)) input.value = "";
    return;
  }
  const norm = (s) => s.replace(/[+#]/g, "");
  const legal = chess
    .moves({ verbose: true })
    .find((m) => m.san === text || norm(m.san) === norm(text));
  if (!legal) {
    setStatus(`Illegal move: ${text}`, "err");
    return;
  }
  if (applyAndAfter(legal, true)) input.value = "";
}

// ── puzzle flow ──────────────────────────────────────────────────────────
function nextPuzzleIndex() {
  const n = PUZZLES.length;
  for (let i = 1; i <= n; i++) {
    const idx = (state.puzzleIdx + i) % n;
    if (!state.puzzleSolved.has(idx)) return idx;
  }
  return (state.puzzleIdx + 1) % n;
}
function startNextPuzzle() {
  if (state.mode !== "puzzle") return;
  startPuzzle(nextPuzzleIndex(), false);
}
function startPuzzle(idx, resume = true) {
  state.gen += 1;
  state.games.puzzle = null;
  state.mode = "puzzle";
  $$("#modes button[data-mode]").forEach((b) => {
    const active = b.dataset.mode === "puzzle";
    b.classList.toggle("active", active);
    b.setAttribute("aria-selected", active ? "true" : "false");
  });
  clearCoachFeedback();
  const pidx = ((idx % PUZZLES.length) + PUZZLES.length) % PUZZLES.length;
  state.startFen = PUZZLES[pidx].fen;
  state.puzzleIdx = pidx;
  const psel = $("#puzzle-select");
  if (psel) psel.value = String(state.puzzleIdx);
  state.puzzleStep = 0;
  state.selected = null;
  state.lastMove = null;
  state.gameOver = false;
  state.busy = false;
  state.battleRunning = false;
  state.redo = [];
  state.blind = false;
  state.orientation = "w";
  stopClock(true);
  state.viewPly = null;
  clearAnnotations();
  clearTimeout(state.chatTimer);
  setChat("");
  resetAnalysis();
  chess.load(PUZZLES[pidx].fen);
  let resumed = false;
  const session = resume ? loadPuzzleSession() : null;
  if (session && session.idx === pidx) {
    try {
      for (const u of session.moves) {
        const mv = uciToMove(u);
        if (!mv) throw new Error("bad saved puzzle move");
        const legal = findLegal(mv.from, mv.to, mv.promotion);
        if (!legal) throw new Error("illegal saved puzzle move");
        const promotion = mv.promotion || legal.promotion || undefined;
        chess.move({ from: mv.from, to: mv.to, ...(promotion ? { promotion } : {}) });
      }
      const hist = chess.history({ verbose: true });
      const last = hist[hist.length - 1];
      state.lastMove = last ? { from: last.from, to: last.to } : null;
      state.puzzleStep = Math.min(session.step, PUZZLES[pidx].solution.length);
      resumed = state.puzzleStep > 0;
    } catch {
      chess.load(PUZZLES[pidx].fen);
      state.puzzleStep = 0;
      state.lastMove = null;
    }
  }
  if (!resumed) clearPuzzleSession();
  renderAll();
  if (resumed) {
    savePuzzleSession();
    if (state.puzzleStep >= PUZZLES[pidx].solution.length) {
      puzzleSolvedNow();
    } else if (state.puzzleStep % 2 === 1) {
      puzzleAdvance();
    } else {
      setStatus(`Resumed ${PUZZLES[pidx].title} — your move.`, "ok");
    }
  } else {
    savePuzzleSession();
    setStatus(`${PUZZLES[pidx].title} — find the move.`, "warn");
  }
  updateModeHelp();
}

function puzzleSolvedNow() {
  const p = PUZZLES[state.puzzleIdx];
  state.gen += 1;
  state.gameOver = true;
  state.busy = false;
  const firstSolve = !state.puzzleSolved.has(state.puzzleIdx);
  state.puzzleSolved.add(state.puzzleIdx);
  saveSolved();
  let gain = 0;
  if (firstSolve) {
    state.puzzlePoints.streak += 1;
    state.puzzlePoints.best = Math.max(state.puzzlePoints.best, state.puzzlePoints.streak);
    gain = puzzlePointsFor(p.tier, state.puzzlePoints.streak);
    state.puzzlePoints.points += gain;
    savePuzzlePoints();
  }
  clearPuzzleSession();
  populateSelectors();
  renderAll();
  setStatus(`Puzzle solved! (${p.tier})${gain ? ` +${gain} pts` : ""}`, "ok");
  showGameOver("Puzzle solved!", p.title + (gain ? ` · +${gain} points` : ""));
}

function puzzleAdvance() {
  if (state.mode !== "puzzle") return;
  const p = PUZZLES[state.puzzleIdx];
  if (state.puzzleStep >= p.solution.length) {
    puzzleSolvedNow();
    return;
  }
  if (state.puzzleStep % 2 === 1) {
    const gen = state.gen;
    const idx = state.puzzleIdx;
    state.busy = true;
    setStatus("Opponent replies…", "warn");
    setTimeout(() => {
      if (gen !== state.gen || state.mode !== "puzzle" || state.puzzleIdx !== idx) return;
      const uci = p.solution[state.puzzleStep];
      state.busy = false;
      if (applyUci(uci)) {
        state.puzzleStep += 1;
        state.selected = null;
        renderAll();
        savePuzzleSession();
        puzzleAdvance();
      } else {
        renderAll();
        setStatus("Puzzle response unavailable — press New to restart.", "err");
      }
    }, 320);
  } else {
    renderAll();
    setStatus("Your move.", "ok");
  }
}

// ── learn flow ───────────────────────────────────────────────────────────
function nextLearnIndex() {
  const n = CHALLENGES.length;
  for (let i = 1; i <= n; i++) {
    const idx = (state.learnIdx + i) % n;
    if (!state.learnSolved.has(idx)) return idx;
  }
  return (state.learnIdx + 1) % n;
}
function startNextLearn() {
  if (state.mode !== "learn") return;
  startLearn(nextLearnIndex());
}
function startLearn(idx) {
  state.gen += 1;
  state.games.learn = null;
  state.mode = "learn";
  $$("#modes button[data-mode]").forEach((b) => {
    const active = b.dataset.mode === "learn";
    b.classList.toggle("active", active);
    b.setAttribute("aria-selected", active ? "true" : "false");
  });
  clearCoachFeedback();
  const cidx = ((idx % CHALLENGES.length) + CHALLENGES.length) % CHALLENGES.length;
  const c = CHALLENGES[cidx];
  state.startFen = c.fen;
  state.learnIdx = cidx;
  saveLearnIdx();
  populateSelectors();
  const lsel = $("#learn-select");
  if (lsel) lsel.value = String(state.learnIdx);
  state.learnStep = 0;
  state.learnHints = 0;
  state.selected = null;
  state.lastMove = null;
  state.gameOver = false;
  state.busy = false;
  state.battleRunning = false;
  state.redo = [];
  state.blind = false;
  state.orientation = c.fen.split(" ")[1] === "b" ? "b" : "w";
  stopClock(true);
  state.viewPly = null;
  clearAnnotations();
  clearTimeout(state.chatTimer);
  setChat("");
  resetAnalysis();
  chess.load(c.fen);
  renderAll();
  setStatus(`${c.title} — ${c.goal}`, "warn");
  updateModeHelp();
}

function learnSolvedNow() {
  const c = CHALLENGES[state.learnIdx];
  state.gen += 1;
  state.gameOver = true;
  state.busy = false;
  state.learnSolved.add(state.learnIdx);
  saveLearnSolved();
  populateSelectors();
  const lsel = $("#learn-select");
  if (lsel) lsel.value = String(state.learnIdx);
  renderAll();
  setStatus(`Challenge solved! (${c.track})`, "ok");
  setOverlay(
    `<div class="result-head neutral">
       <span class="result-kicker">Learn · ${escHtml(c.track)}</span>
       <h2>${escHtml(c.title)}</h2>
       <p>Challenge solved!</p>
     </div>
     <p class="learn-explain">${escHtml(c.explain)}</p>
     <div class="result-actions">
       <button id="ov-learn-next" class="primary" type="button">Next challenge</button>
       <button id="ov-learn-restart" class="secondary" type="button">Restart</button>
       <button id="ov-close" class="ghost" type="button">Review board</button>
     </div>`,
    (modal) => {
      modal.querySelector("#ov-learn-next").onclick = () => {
        closeOverlay();
        startNextLearn();
      };
      modal.querySelector("#ov-learn-restart").onclick = () => {
        closeOverlay();
        startLearn(state.learnIdx);
      };
      modal.querySelector("#ov-close").onclick = closeOverlay;
    },
    "modal-result"
  );
}

function learnAdvance() {
  if (state.mode !== "learn") return;
  const c = CHALLENGES[state.learnIdx];
  if (state.learnStep >= c.solution.length) {
    learnSolvedNow();
    return;
  }
  if (state.learnStep % 2 === 1) {
    const gen = state.gen;
    const idx = state.learnIdx;
    state.busy = true;
    setStatus("Opponent replies…", "warn");
    setTimeout(() => {
      if (gen !== state.gen || state.mode !== "learn" || state.learnIdx !== idx) return;
      const uci = c.solution[state.learnStep];
      state.busy = false;
      if (applyUci(uci)) {
        state.learnStep += 1;
        state.selected = null;
        renderAll();
        learnAdvance();
      } else {
        renderAll();
        setStatus("Challenge response unavailable — press Restart.", "err");
      }
    }, 320);
  } else {
    renderAll();
    setStatus(`Your move — ${c.goal}`, "ok");
  }
}

// ── new games / modes ────────────────────────────────────────────────────
function newChess() {
  const fresh = new Chess();
  // chess has no reset method exposed; load starting FEN
  chess.load(fresh.fen());
  state.startFen = fresh.fen();
}
function newGame() {
  state.gen += 1;
  state.games[state.mode] = null;
  stopClock(true);
  clearAnnotations();
  state.viewPly = null;
  state.gameOver = false;
  state.busy = false;
  state.battleRunning = false;
  state.reviewRun += 1;
  state.reviewBusy = false;
  state.reviewCache = null;
  state.blind = state.mode === "blind";
  state.selected = null;
  state.lastMove = null;
  state.redo = [];
  state.hint = null;
  state.evalScore = null;
  state.puzzleStep = 0;
  state.learnStep = 0;
  state.learnHints = 0;
  clearCoachFeedback();
  clearTimeout(state.chatTimer);
  setChat("");
  resetAnalysis();
  if (state.mode === "puzzle") {
    startPuzzle(state.puzzleIdx, false);
    return;
  }
  if (state.mode === "learn") {
    startLearn(state.learnIdx);
    return;
  }
  newChess();
  if (state.mode === "battle") {
    state.orientation = "w";
    renderAll();
    setStatus("Battle: pick two opponents and press Start battle.", "warn");
    return;
  }
  state.orientation =
    state.mode === "kilo" ? state.kiloSide :
    state.mode === "blind" || state.mode === "bot" ? state.humanSide : "w";
  initClocks();
  renderAll();
  setStatus("New game — White to move.");
  const gen = state.gen;
  if ((state.mode === "bot" || state.mode === "blind") && state.humanSide === "b") {
    scheduleTurn();
  }
  if (state.mode === "kilo" && state.kiloSide === "b") {
    const loading = loadKiloModels();
    if (state.kiloModel) scheduleTurn();
    else loading.then(() => { if (gen === state.gen) scheduleTurn(); });
  }
  if (state.mode === "bot" || state.mode === "blind") {
    const bot = botAt(state.botIdx);
    setTimeout(() => {
      if (gen !== state.gen) return;
      if (bot.intro) {
        setChat(`${bot.name}: “${bot.intro}”`);
        clearTimeout(state.chatTimer);
        state.chatTimer = setTimeout(() => setChat(""), 6000);
      } else {
        speakBot(bot, "own");
      }
    }, 350);
  }
  scheduleAutoAnalyse();
}

function saveCurrentMode() {
  state.games[state.mode] = {
    startFen: state.startFen,
    moves: chess.history({ verbose: true }).map((m) => moveToUci(m)),
    orientation: state.orientation,
    lastMove: state.lastMove,
    redo: state.redo.slice(),
    gameOver: state.gameOver,
    puzzleIdx: state.puzzleIdx,
    puzzleStep: state.puzzleStep,
    learnIdx: state.learnIdx,
    learnStep: state.learnStep,
    learnHints: state.learnHints,
    clocks: state.clocks && state.clocks.base
      ? { w: state.clocks.w, b: state.clocks.b, inc: state.clocks.inc, base: state.clocks.base, running: false, last: 0 }
      : null,
  };
}

function restoreMode(mode) {
  const snap = state.games[mode];
  if (!snap) return false;
  try {
    chess.load(snap.startFen || START_FEN);
    for (const u of snap.moves || []) {
      const mv = uciToMove(u);
      if (!mv) throw new Error("bad snapshot move");
      const legal = findLegal(mv.from, mv.to, mv.promotion);
      if (!legal) throw new Error("illegal snapshot move");
      const promotion = mv.promotion || legal.promotion || undefined;
      chess.move({ from: mv.from, to: mv.to, ...(promotion ? { promotion } : {}) });
    }
  } catch {
    return false;
  }
  state.startFen = snap.startFen || START_FEN;
  state.orientation = snap.orientation || (mode === "bot" || mode === "blind" ? state.humanSide : mode === "kilo" ? state.kiloSide : "w");
  state.blind = mode === "blind";
  state.lastMove = snap.lastMove || null;
  state.redo = Array.isArray(snap.redo) ? snap.redo : [];
  state.gameOver = !!snap.gameOver;
  state.puzzleIdx = Number.isInteger(snap.puzzleIdx) ? ((snap.puzzleIdx % PUZZLES.length) + PUZZLES.length) % PUZZLES.length : 0;
  state.puzzleStep = Number.isInteger(snap.puzzleStep) ? snap.puzzleStep : 0;
  state.learnIdx = Number.isInteger(snap.learnIdx) ? ((snap.learnIdx % CHALLENGES.length) + CHALLENGES.length) % CHALLENGES.length : state.learnIdx;
  state.learnStep = Number.isInteger(snap.learnStep) ? snap.learnStep : 0;
  state.learnHints = Number.isInteger(snap.learnHints) ? snap.learnHints : 0;
  state.selected = null;
  state.hint = null;
  state.viewPly = null;
  state.busy = false;
  state.battleRunning = false;
  stopClock(true);
  if (CLOCK_MODES.has(mode) && snap.clocks && snap.clocks.base > 0 && !state.gameOver && snap.clocks.w > 0 && snap.clocks.b > 0) {
    state.clocks = { ...snap.clocks, running: true, last: performance.now() };
    if (mode === "battle") state.clocks.running = false;
    else startClockTimer();
  }
  clearAnnotations();
  clearTimeout(state.chatTimer);
  setChat("");
  resetAnalysis();
  if (mode === "puzzle") {
    const psel = $("#puzzle-select");
    if (psel) psel.value = String(state.puzzleIdx);
  }
  if (mode === "learn") {
    const lsel = $("#learn-select");
    if (lsel) lsel.value = String(state.learnIdx);
  }
  renderAll();
  if (mode === "learn") {
    const c = CHALLENGES[state.learnIdx];
    if (state.gameOver || state.learnStep >= c.solution.length) {
      setStatus("Challenge solved — press Next or Restart.", "ok");
    } else if (state.learnStep % 2 === 1) {
      learnAdvance();
    } else {
      setStatus(`Your move — ${c.goal}`, "ok");
    }
  } else if (state.gameOver) {
    setStatus("Game over — review the board or start a new game.", "warn");
  } else if (mode === "battle") {
    setStatus(chess.history().length ? "Battle paused — press Start battle to continue." : "Battle: pick two opponents and press Start battle.", "warn");
  } else if (mode === "puzzle") {
    if (state.puzzleStep % 2 === 1) puzzleAdvance();
    else setStatus("Your move.", "ok");
  } else {
    scheduleTurn();
  }
  return true;
}

function setMode(mode) {
  if (mode === state.mode) return;
  saveCurrentMode();
  state.gen += 1;
  state.busy = false;
  state.battleRunning = false;
  state.mode = mode;
  $$("#modes button[data-mode]").forEach((b) => {
    const active = b.dataset.mode === mode;
    b.classList.toggle("active", active);
    b.setAttribute("aria-selected", active ? "true" : "false");
  });
  if (mode === "kilo") loadKiloModels();
  if (restoreMode(mode)) return;
  newGame();
}

function startBattle() {
  if (state.mode !== "battle") return;
  if (!chess.history().length || state.gameOver) newGame();
  state.battleRunning = true;
  if (state.clocks && state.clocks.base > 0 && !state.clocks.running && state.clocks.w > 0 && state.clocks.b > 0) {
    startClockTimer();
  }
  renderAll();
  setStatus(`Battle: ${botNameFor("battle")}`, "warn");
  scheduleTurn();
}

// ── engine actions ───────────────────────────────────────────────────────
async function runHint() {
  if (state.mode === "puzzle") {
    if (state.gameOver) return;
    if (!isHumanTurn()) {
      setStatus("Wait for the opponent to reply first.", "warn");
      return;
    }
    const p = PUZZLES[state.puzzleIdx];
    const uci = p && p.solution[state.puzzleStep];
    const mv = uciToMove(uci);
    if (!mv) {
      setStatus("No hint available for this position.", "warn");
      return;
    }
    const legal = findLegal(mv.from, mv.to, mv.promotion);
    const san = legal ? legal.san : uci;
    state.hint = { from: mv.from, to: mv.to };
    $("#engine-line").textContent = `Hint: ${san} (${uci})`;
    renderBoard();
    setStatus(`Hint: ${san}`, "ok");
    return;
  }
  if (state.mode === "learn") {
    if (state.gameOver) return;
    const c = CHALLENGES[state.learnIdx];
    if (!c) return;
    if (state.learnHints >= c.hints.length) {
      setStatus("All hints shown — try the move, Restart or Next.", "warn");
      return;
    }
    const n = state.learnHints + 1;
    const h = c.hints[state.learnHints];
    state.learnHints += 1;
    $("#engine-line").textContent = `Hint ${n}/${c.hints.length}: ${h}`;
    setStatus(`Hint ${n}/${c.hints.length}: ${h}`, "ok");
    return;
  }
  if (!isHumanTurn()) {
    setStatus("Hint is only available on your turn.", "warn");
    return;
  }
  if (state.hintBusy || state.analyseBusy || state.reviewBusy) return;
  cancelAutoAnalyse();
  state.hintBusy = true;
  syncAnalysisButtons();
  const gen = state.gen;
  const fen = chess.fen();
  try {
    const ok = await ensureEngine();
    if (gen !== state.gen || chess.fen() !== fen) return;
    if (!ok) {
      setStatus("Stockfish is unavailable in this browser.", "err");
      return;
    }
    setStatus("Stockfish is thinking…", "warn");
    const res = await engine.bestMove(fen, { movetime: 400, timeoutMs: 4500 });
    if (gen !== state.gen || chess.fen() !== fen) return;
    if (res.uci) {
      const mv = uciToMove(res.uci);
      const legal = findLegal(mv.from, mv.to, mv.promotion);
      const san = legal ? legal.san : res.uci;
      state.hint = { from: mv.from, to: mv.to };
      $("#engine-line").textContent = `Hint: ${san} (${res.uci})`;
      renderBoard();
      setStatus(`Hint: ${san}`, "ok");
    } else {
      setStatus("No hint available for this position.", "warn");
    }
  } catch (err) {
    if (gen === state.gen && !state.gameOver) setStatus("Hint failed: " + err.message, "err");
  } finally {
    state.hintBusy = false;
    syncAnalysisButtons();
  }
}

function evalReading(score, turnSide) {
  const sign = turnSide === "w" ? 1 : -1;
  if (score && "mate" in score) {
    const rawMate = score.mate;
    if (rawMate === 0) {
      const winner = turnSide === "w" ? "Black" : "White";
      return { text: `${winner} mates (0)`, pct: winner === "White" ? 100 : 0 };
    }
    const m = rawMate * sign;
    return { text: `${m > 0 ? "White" : "Black"} mates in ${Math.abs(m)}`, pct: m > 0 ? 100 : 0 };
  }
  if (score && "cp" in score) {
    const cp = score.cp * sign;
    return {
      text: `${cp > 0 ? "+" : ""}${(cp / 100).toFixed(2)}`,
      pct: Math.max(3, Math.min(97, 50 + Math.tanh(cp / 350) * 45)),
    };
  }
  return { text: "0.00", pct: 50 };
}

async function runAnalyse() {
  if (state.hintBusy || state.analyseBusy || state.reviewBusy) return;
  cancelAutoAnalyse();
  state.analyseBusy = true;
  syncAnalysisButtons();
  const gen = state.gen;
  const fen = chess.fen();
  const turnSide = fen.split(" ")[1] === "w" ? "w" : "b";
  const side = turnSide === "w" ? "White" : "Black";
  try {
    if (!state.gameOver) setStatus("Analysing position…", "warn");
    $("#engine-line").textContent = "Starting Stockfish…";
    if (!engine.ready) $("#engine-line").textContent = "Loading Stockfish engine…";
    const ok = await ensureEngine();
    if (gen !== state.gen || chess.fen() !== fen) return;
    if (!ok) {
      $("#engine-line").textContent = "Stockfish is unavailable in this browser.";
      if (!state.gameOver) setStatus("Stockfish is unavailable in this browser.", "err");
      return;
    }
    const res = await engine.bestMove(fen, {
      movetime: 900,
      timeoutMs: 6000,
      onEval: (score) => {
        if (gen !== state.gen || chess.fen() !== fen) return;
        const live = evalReading(score, turnSide);
        $("#eval-fill").style.height = `${live.pct}%`;
        const liveLabel = $("#eval-label");
        if (liveLabel) liveLabel.textContent = live.text;
        const lean = live.pct > 50 ? "White better" : live.pct < 50 ? "Black better" : "level";
        $("#engine-line").textContent = `Eval: ${live.text} (${side} to move) · ${lean}…`;
      },
    });
    if (gen !== state.gen || chess.fen() !== fen) return;
    state.evalScore = res.evalScore;
    const reading = evalReading(res.evalScore, turnSide);
    const mv = res.uci ? uciToMove(res.uci) : null;
    let san = res.uci || "—";
    if (mv) {
      const legal = findLegal(mv.from, mv.to, mv.promotion);
      if (legal) san = legal.san;
    }
    $("#engine-line").textContent = `Eval: ${reading.text} (${side} to move)\nBest move: ${san}`;
    $("#eval-fill").style.height = `${reading.pct}%`;
    const finalLabel = $("#eval-label");
    if (finalLabel) finalLabel.textContent = reading.text.replace(/^\+/, "+");
    if (!state.gameOver) setStatus("Analysis complete.", "ok");
  } catch (err) {
    $("#engine-line").textContent = "Analysis failed: " + err.message;
    if (gen === state.gen && !state.gameOver) setStatus("Analysis failed: " + err.message, "err");
  } finally {
    state.analyseBusy = false;
    syncAnalysisButtons();
  }
}

function escHtml(v) {
  return String(v).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
}
function reviewEval(fen, score) {
  const white = fen.split(" ")[1] === "w";
  const sign = white ? 1 : -1;
  if (!score) return { cp: 0, mate: null, text: "0.00" };
  if ("mate" in score) {
    const m = score.mate * sign;
    return { cp: m > 0 ? 20000 : -20000, mate: m, text: m > 0 ? `M${m}` : `-M${Math.abs(m)}` };
  }
  const cp = (score.cp || 0) * sign;
  return { cp, mate: null, text: `${cp >= 0 ? "+" : ""}${(cp / 100).toFixed(2)}` };
}
function reviewWin(score, fen, forWhite) {
  if (!score) return 0.5;
  const white = fen.split(" ")[1] === "w";
  const sign = white ? 1 : -1;
  if ("mate" in score) {
    const m = score.mate * sign;
    const whiteWins = m > 0;
    return whiteWins === forWhite ? 1 : 0;
  }
  const cp = (score.cp || 0) * sign * (forWhite ? 1 : -1);
  return 1 / (1 + Math.exp(-0.00368208 * cp));
}
function reviewAccuracy(before, after) {
  const d = Math.max(0, before - after);
  return Math.max(0, Math.min(100, 103.1668 * Math.exp(-0.04354 * d * 100) - 3.1669));
}
function reviewBoardHtml(fen, from, to) {
  const tmp = new Chess();
  try { tmp.load(fen); } catch { return ""; }
  const rows = state.orientation === "w" ? [7, 6, 5, 4, 3, 2, 1, 0] : [0, 1, 2, 3, 4, 5, 6, 7];
  const cols = state.orientation === "w" ? [0, 1, 2, 3, 4, 5, 6, 7] : [7, 6, 5, 4, 3, 2, 1, 0];
  let html = `<div class="review-board" role="img" aria-label="Board preview">`;
  for (const r of rows) {
    for (const c of cols) {
      const sq = FILES[c] + (r + 1);
      const piece = tmp.get(sq);
      const light = (r + c) % 2 === 0;
      const cls = `sq ${light ? "dark" : "light"}${sq === from || sq === to ? " last" : ""}`;
      html += `<div class="${cls}" data-square="${sq}">`;
      if (piece) html += `<img class="piece ${piece.color}" src="vendor/pieces/${piece.color}${piece.type.toUpperCase()}.svg" alt="">`;
      html += `</div>`;
    }
  }
  return html + `</div>`;
}
function reviewPhase(fen) {
  const parts = String(fen || "").split(" ");
  const placement = parts[0] || "";
  let nonPawn = 0;
  for (const ch of placement) {
    if (ch === "q" || ch === "Q") nonPawn += 9;
    else if (ch === "r" || ch === "R") nonPawn += 5;
    else if (ch === "b" || ch === "B" || ch === "n" || ch === "N") nonPawn += 3;
  }
  const fullmove = Math.max(1, parseInt(parts[5] || "1", 10) || 1);
  if (fullmove <= 10) return 1;
  if (fullmove >= 25 || nonPawn <= 13) return 3;
  return 2;
}
function reviewVerdict(loss, best) {
  if (best) return "Best";
  if (loss < 0.02) return "Excellent";
  if (loss < 0.05) return "Good";
  if (loss < 0.10) return "Inaccuracy";
  if (loss < 0.20) return "Mistake";
  return "Blunder";
}
function reviewKey() {
  const hist = chess.history({ verbose: true });
  return `${state.mode}|${state.startFen || START_FEN}|${hist.map((m) => moveToUci(m)).join(" ")}`;
}

function badgeHtml(v) {
  const glyph = { Best: "★", Excellent: "!", Good: "✓", Inaccuracy: "?", Mistake: "?!", Blunder: "??" };
  return `<span class="review-badge ${v.toLowerCase()}"><i>${glyph[v] || "•"}</i>${v}</span>`;
}

// ── live coach ───────────────────────────────────────────────────────────
const COACH_GLYPHS = { Best: "★", Excellent: "!", Good: "✓", Inaccuracy: "?", Mistake: "?!", Blunder: "??" };
function currentCoach() {
  return COACHES.find((c) => c.id === state.settings.coachId) || COACHES[0];
}
function coachVoice(verdict) {
  const c = currentCoach();
  return (c.lines && c.lines[verdict]) || COACH_TIPS[verdict] || "";
}
const COACH_TIPS = {
  Best: "top move, exactly what Stockfish wanted.",
  Excellent: "nearly perfect, keeps your advantage.",
  Good: "solid, though there was something sharper.",
  Inaccuracy: "slightly loose — check the best move.",
  Mistake: "gives away ground — check checks, captures, threats.",
  Blunder: "big swing — slow down and look for forcing replies.",
};
function clearCoachFeedback() {
  state.coachSeq += 1;
  state.coachMsg = "";
  state.coachVerdict = "";
  state.coachStats = {};
  state.coachTipBusy = false;
  state.coachBest = null;
}
function syncCoachUI() {
  const toggle = $("#coach-toggle");
  if (toggle) toggle.checked = !!state.settings.coach;
  const coach = currentCoach();
  const card = $("#coach-card");
  if (card) {
    card.classList.remove("best", "excellent", "good", "inaccuracy", "mistake", "blunder");
    if (state.coachVerdict) card.classList.add(state.coachVerdict.toLowerCase());
    card.style.setProperty("--coach-accent", coach.accent || "#81b64c");
  }
  const avatarBtn = $("#coach-avatar");
  if (avatarBtn) {
    const img = avatarBtn.querySelector("img");
    if (img) {
      img.src = `vendor/pieces/${coach.avatar}.svg`;
      img.alt = coach.name;
    }
    avatarBtn.title = `Switch coach (${coach.name})`;
    avatarBtn.setAttribute("aria-label", `Switch coach — current: ${coach.name}`);
    avatarBtn.style.background = `${coach.accent}26`;
  }
  const nameEl = $("#coach-name");
  if (nameEl) nameEl.textContent = coach.name;
  const titleEl = $("#coach-title");
  if (titleEl) titleEl.textContent = coach.title;
  const msg = $("#coach-msg");
  if (msg) {
    if (state.coachMsg) {
      msg.textContent = state.coachMsg;
    } else if (state.settings.coach) {
      msg.textContent = `${coach.name} is watching — make a move for feedback, or press Hint.`;
    } else {
      msg.textContent = "Turn on Coach for move-by-move feedback, or press Hint for a nudge about the position.";
    }
  }
  const stats = $("#coach-stats");
  if (stats) {
    const parts = Object.entries(state.coachStats)
      .filter(([, n]) => n > 0)
      .map(([v, n]) => `${COACH_GLYPHS[v] || v} ${n}`);
    if (parts.length) {
      stats.textContent = parts.join(" · ");
      stats.style.display = "inline-flex";
    } else {
      stats.textContent = "";
      stats.style.display = "none";
    }
  }
  const tipBtn = $("#btn-coach-tip");
  if (tipBtn) tipBtn.disabled = state.gameOver || state.mode === "battle" || state.coachTipBusy;
  const threatBtn = $("#btn-coach-threat");
  if (threatBtn) threatBtn.disabled = state.gameOver || state.mode === "battle" || state.coachTipBusy;
}
function sanForUci(fen, uci) {
  if (!uci) return "";
  const mv = uciToMove(uci);
  if (!mv) return uci;
  try {
    const tmp = new Chess();
    tmp.load(fen);
    const legal = tmp.moves({ verbose: true }).find(
      (m) => m.from === mv.from && m.to === mv.to && (!mv.promotion || m.promotion === mv.promotion)
    );
    return legal ? legal.san : uci;
  } catch {
    return uci;
  }
}
function coachReviewLastMove() {
  const hist = chess.history({ verbose: true });
  if (!hist.length) return;
  const last = hist[hist.length - 1];
  const postFen = chess.fen();
  const tmp = new Chess();
  try {
    tmp.load(state.startFen || START_FEN);
    for (let i = 0; i < hist.length - 1; i++) tmp.move(hist[i].san);
  } catch {
    return;
  }
  const preFen = tmp.fen();
  const playedUci = moveToUci(last);
  const moverWhite = last.color === "w";
  const seq = ++state.coachSeq;
  const gen = state.gen;
  state.coachVerdict = "";
  state.coachMsg = "Coach is reviewing the move…";
  syncCoachUI();
  (async () => {
    try {
      const ok = await ensureEngine();
      if (seq !== state.coachSeq || gen !== state.gen || !state.settings.coach) return;
      if (!ok) {
        state.coachMsg = "Coach unavailable — Stockfish failed to load.";
        syncCoachUI();
        return;
      }
      const before = await engine.bestMove(preFen, { movetime: 250, timeoutMs: 5000 });
      if (seq !== state.coachSeq || gen !== state.gen || !state.settings.coach) return;
      const after = await engine.bestMove(postFen, { movetime: 250, timeoutMs: 5000 });
      if (seq !== state.coachSeq || gen !== state.gen || !state.settings.coach) return;
      const wBefore = reviewWin(before.evalScore, preFen, moverWhite);
      const wAfter = reviewWin(after.evalScore, postFen, moverWhite);
      const loss = Math.max(0, wBefore - wAfter);
      const best = !!(before.uci && before.uci === playedUci);
      const verdict = reviewVerdict(loss, best);
      const glyph = COACH_GLYPHS[verdict] || "•";
      let text = `${glyph} ${verdict}: ${last.san} — ${coachVoice(verdict)}`;
      if (!best && before.uci) {
        const bestSan = sanForUci(preFen, before.uci);
        if (bestSan && bestSan !== last.san) text += ` (best ${bestSan})`;
      }
      state.coachVerdict = verdict;
      state.coachMsg = text;
      state.coachStats[verdict] = (state.coachStats[verdict] || 0) + 1;
      syncCoachUI();
    } catch (err) {
      if (seq === state.coachSeq && gen === state.gen && state.settings.coach) {
        state.coachMsg = "Coach analysis failed: " + (err && err.message ? err.message : "error");
        syncCoachUI();
      }
    }
  })();
}
async function coachTip() {
  if (state.gameOver || state.mode === "battle" || state.coachTipBusy) return;
  if (state.mode === "puzzle" || state.mode === "learn") {
    runHint();
    return;
  }
  // Stockfish reads the side to move as "you" — never suggest the opponent's
  // move while it is their turn (bot thinking, blind, Kilo, etc.).
  if (!isHumanTurn()) {
    state.coachMsg = "Hold on — it's not your turn yet. Wait for your opponent to move.";
    state.coachVerdict = "";
    syncCoachUI();
    return;
  }
  const gen = state.gen;
  const fen = chess.fen();
  const coach = currentCoach();
  // Second press on the same position reveals the move Stockfish likes.
  if (state.coachBest && state.coachBest.fen === fen) {
    const { from, to, san } = state.coachBest;
    if (state.settings.coachArrows) state.hint = { from, to };
    state.coachMsg = `Try ${san}. ${coach.lines.Best}`;
    state.coachVerdict = "Best";
    renderBoard();
    syncCoachUI();
    return;
  }
  state.coachTipBusy = true;
  state.coachMsg = `${coach.name} is looking for a hint…`;
  state.coachVerdict = "";
  syncCoachUI();
  try {
    const ok = await ensureEngine();
    if (gen !== state.gen || chess.fen() !== fen) return;
    if (!ok) {
      state.coachMsg = "Coach unavailable — Stockfish failed to load.";
      return;
    }
    const res = await engine.bestMove(fen, { movetime: 500, timeoutMs: 5000 });
    if (gen !== state.gen || chess.fen() !== fen) return;
    if (res.uci) {
      const mv = uciToMove(res.uci);
      const legal = findLegal(mv.from, mv.to, mv.promotion);
      const san = legal ? legal.san : res.uci;
      state.coachBest = { fen, from: mv.from, to: mv.to, san };
      state.coachMsg = `${coach.name}: ${coach.hint} Press Hint again to reveal the move.`;
    } else {
      state.coachMsg = "No hint available for this position.";
    }
  } catch (err) {
    if (gen === state.gen) state.coachMsg = "Hint failed: " + (err && err.message ? err.message : "error");
  } finally {
    state.coachTipBusy = false;
    syncCoachUI();
  }
}
async function coachThreat() {
  if (state.gameOver || state.mode === "battle" || state.coachTipBusy) return;
  if (state.mode === "puzzle" || state.mode === "learn") return;
  // The scan flips the side to move to the opponent, which only means
  // "opponent" when it is actually the human's turn right now.
  if (!isHumanTurn()) {
    state.coachMsg = "Hold on — it's not your turn yet. Wait for your opponent to move.";
    state.coachVerdict = "";
    syncCoachUI();
    return;
  }
  const gen = state.gen;
  const fen = chess.fen();
  const coach = currentCoach();
  state.coachTipBusy = true;
  state.coachMsg = `${coach.name} is scanning for threats…`;
  state.coachVerdict = "";
  syncCoachUI();
  try {
    const ok = await ensureEngine();
    if (gen !== state.gen || chess.fen() !== fen) return;
    if (!ok) {
      state.coachMsg = "Coach unavailable — Stockfish failed to load.";
      return;
    }
    // Flip the side to move and ask what the opponent would like to play.
    const parts = fen.split(" ");
    const opp = parts[1] === "w" ? "b" : "w";
    const threatFen = [parts[0], opp, parts[2] || "-", "-", parts[4] || "0", parts[5] || "1"].join(" ");
    const res = await engine.bestMove(threatFen, { movetime: 400, timeoutMs: 5000 });
    if (gen !== state.gen || chess.fen() !== fen) return;
    if (res.uci) {
      const mv = uciToMove(res.uci);
      const san = sanForUci(threatFen, res.uci);
      if (mv && state.settings.coachArrows && !state.arrows.some((a) => a.from === mv.from && a.to === mv.to && a.color === "red")) {
        state.arrows.push({ from: mv.from, to: mv.to, color: "red" });
      }
      state.coachMsg = `${coach.name}: watch out — ${san} is the idea your opponent is eyeing.`;
      renderBoard();
    } else {
      state.coachMsg = "No clear threat in this position.";
    }
  } catch (err) {
    if (gen === state.gen) state.coachMsg = "Threat scan failed: " + (err && err.message ? err.message : "error");
  } finally {
    state.coachTipBusy = false;
    syncCoachUI();
  }
}
function openCoachPicker() {
  const cur = currentCoach();
  setOverlay(
    `<h2>Choose your Coach</h2>
     <p class="hint-line" style="margin-top:0">Each coach has their own look and voice. Your pick is used for live feedback, hints and Game Review.</p>
     <div class="coach-grid">${COACHES.map(
       (c) => `<button type="button" class="coach-opt${c.id === cur.id ? " sel" : ""}" data-coach="${escHtml(c.id)}">
         <span class="coach-av" style="background:${c.accent}26"><img src="vendor/pieces/${c.avatar}.svg" alt=""></span>
         <span class="coach-opt-text"><strong>${escHtml(c.name)}</strong><small>${escHtml(c.title)} — ${escHtml(c.tagline)}</small></span>
         ${c.id === cur.id ? '<span class="pill">Current</span>' : ""}
       </button>`
     ).join("")}</div>
     <div class="row"><button id="ov-close" class="primary" type="button">Done</button></div>`,
    (modal) => {
      modal.querySelectorAll("[data-coach]").forEach((btn) =>
        btn.addEventListener("click", () => {
          state.settings.coachId = btn.dataset.coach;
          saveSettings();
          const coach = currentCoach();
          state.coachVerdict = "";
          state.coachMsg = `${coach.name} (${coach.title}) is ready — ${coach.tagline}`;
          syncCoachUI();
          closeOverlay();
          setStatus(`${coach.name} is now your coach.`, "ok");
        })
      );
      modal.querySelector("#ov-close").addEventListener("click", closeOverlay);
    }
  );
}
function enableCoach() {
  state.settings.coach = true;
  saveSettings();
  const playable = ["pvp", "bot", "blind", "kilo"].includes(state.mode);
  if (!playable) setMode("bot");
  if (state.gameOver) newGame();
  syncCoachUI();
  renderAll();
  setStatus("Coach on — make a move for live feedback.", "ok");
}

async function analyseGame(gen, runId, onProgress) {
  const hist = chess.history({ verbose: true });
  const startFen = state.startFen || START_FEN;
  const fens = [startFen];
  const sans = [];
  const ucis = [];
  const tmp = new Chess();
  tmp.load(startFen);
  for (const m of hist) {
    sans.push(m.san);
    ucis.push(moveToUci(m));
    tmp.move(m.san);
    fens.push(tmp.fen());
  }
  const ok = await ensureEngine();
  if (!ok) throw new Error("Stockfish is unavailable in this browser.");
  const evals = [];
  const bests = [];
  for (let i = 0; i < fens.length; i++) {
    if (state.reviewRun !== runId || gen !== state.gen) return null;
    if (onProgress) onProgress(i, fens.length);
    const res = await engine.bestMove(fens[i], { movetime: 220, timeoutMs: 3500 });
    if (state.reviewRun !== runId || gen !== state.gen) return null;
    evals.push(res.evalScore);
    bests.push(res.uci);
  }
  const plies = [];
  const newSide = () => ({ acc: [], acpl: [], counts: {}, phases: { 1: [], 2: [], 3: [] } });
  const white = newSide();
  const black = newSide();
  for (let i = 0; i < hist.length; i++) {
    const before = evals[i];
    const after = evals[i + 1];
    const color = fens[i].split(" ")[1] === "w" ? "w" : "b";
    const wBefore = reviewWin(before, fens[i], color === "w");
    const wAfter = reviewWin(after, fens[i + 1], color === "w");
    const loss = Math.max(0, wBefore - wAfter);
    const best = bests[i] && ucis[i] === bests[i];
    const verdict = reviewVerdict(loss, best);
    const acc = reviewAccuracy(wBefore, wAfter);
    const side = color === "w" ? white : black;
    const cpB = reviewEval(fens[i], before).cp;
    const cpA = reviewEval(fens[i + 1], after).cp;
    const lossCp = Math.max(0, color === "w" ? cpB - cpA : cpA - cpB);
    const phase = reviewPhase(fens[i]);
    side.acc.push(acc);
    side.acpl.push(lossCp);
    side.phases[phase].push(acc);
    side.counts[verdict] = (side.counts[verdict] || 0) + 1;
    let bestSan = bests[i] || "—";
    if (bests[i]) {
      const t = new Chess();
      try {
        t.load(fens[i]);
        const mv = uciToMove(bests[i]);
        if (mv) {
          const legal = t.moves({ verbose: true }).find((x) => x.from === mv.from && x.to === mv.to && (!mv.promotion || x.promotion === mv.promotion));
          if (legal) bestSan = legal.san;
        }
      } catch { /* keep uci */ }
    }
    plies.push({ san: sans[i], color, verdict, acc, lossCp, phase, evalText: reviewEval(fens[i + 1], after).text, bestSan, best, fen: fens[i + 1], from: hist[i].from, to: hist[i].to });
  }
  const avg = (a) => a.length ? a.reduce((x, y) => x + y, 0) / a.length : 0;
  const wa = avg(white.acc), ba = avg(black.acc);
  const cpSeries = evals.map((sc, i) => Math.max(-10, Math.min(10, reviewEval(fens[i], sc).cp / 100)));
  const pts = cpSeries.map((v, i) => `${Math.round((i / Math.max(1, cpSeries.length - 1)) * 100)},${Math.round(38 - (v / 10) * 34)}`).join(" ");
  let coach = wa > ba + 8 ? `White was sharper (${wa.toFixed(0)}% vs ${ba.toFixed(0)}%).` : ba > wa + 8 ? `Black was sharper (${ba.toFixed(0)}% vs ${wa.toFixed(0)}%).` : `Very close game (${wa.toFixed(0)}% vs ${ba.toFixed(0)}%).`;
  const worst = plies.filter((p) => p.verdict === "Blunder" || p.verdict === "Mistake").sort((a, b) => b.lossCp - a.lossCp)[0];
  if (worst) coach += ` Biggest ${worst.verdict.toLowerCase()}: ${worst.color === "w" ? "White" : "Black"} ${worst.san}.`;
  const areaPts = `0,0 100,0 ${pts.split(" ").reverse().join(" ")}`;
  return { plies, white, black, wa, ba, coach, pts, areaPts };
}

function reportCardHtml(label, color, side, acc) {
  const avgPhase = (arr) => (arr && arr.length ? arr.reduce((x, y) => x + y, 0) / arr.length : -1);
  const phases = [1, 2, 3].map((i) => avgPhase(side.phases[i]));
  const skills = [
    ["Opening", phases[0]],
    ["Tactics", tacticsScore(side.counts)],
    ["Strategy", phases[1]],
    ["Endgame", phases[2]],
  ];
  const tips = reportTakeaways(side.counts, phases);
  return `<div class="rc-player ${color}">
      <div class="rc-top"><span>${label}</span><em>${escHtml(reportRating(acc))}</em></div>
      ${skills.map(([name, v]) => `<div class="rc-skill"><span>${name}</span><i><b style="width:${v < 0 ? 0 : Math.max(0, Math.min(100, v))}%"></b></i><em>${v < 0 ? "–" : Math.round(v)}</em></div>`).join("")}
      <ul class="rc-takeaways">${tips.map((x) => `<li>${escHtml(x)}</li>`).join("")}</ul>
    </div>`;
}
function showReviewModal(data) {
  const { plies, white, black, wa, ba, coach: coachNote, pts, areaPts } = data;
  const persona = currentCoach();
  const avg = (a) => a.length ? a.reduce((x, y) => x + y, 0) / a.length : 0;
  const phasePct = (arr) => arr.length ? `${Math.round(avg(arr))}%` : "–";
  const acpl = (arr) => arr.length ? Math.round(avg(arr)) : 0;
  const summary = (name, side, acc, color) => `<div class="review-player ${color}">
      <div class="rp-head">
        <span class="rp-avatar"><img src="vendor/pieces/${color}K.svg" alt=""></span>
        <span><span class="rp-label">${name}</span><strong>${color === "w" ? "White" : "Black"}</strong></span>
        <span class="acc">${acc.toFixed(1)}%</span>
      </div>
      <div class="rp-stats">
        <span>Best <b>${side.counts.Best || 0}</b></span>
        <span>Excellent <b>${side.counts.Excellent || 0}</b></span>
        <span>Good <b>${side.counts.Good || 0}</b></span>
        <span>Inaccuracies <b>${side.counts.Inaccuracy || 0}</b></span>
        <span>Mistakes <b>${side.counts.Mistake || 0}</b></span>
        <span>Blunders <b>${side.counts.Blunder || 0}</b></span>
      </div>
      <div class="rp-phases">Opening ${phasePct(side.phases[1])} · Middlegame ${phasePct(side.phases[2])} · Endgame ${phasePct(side.phases[3])} · ACPL ${acpl(side.acpl)}</div>
    </div>`;
  const rows = plies.map((p, i) => `<tr class="review-row" data-i="${i}" tabindex="0" role="button" aria-label="Preview move ${i + 1}: ${escHtml(p.san)}"><td class="review-move">${Math.floor(i / 2) + 1}${p.color === "w" ? "." : "…"} ${escHtml(p.san)}</td><td>${badgeHtml(p.verdict)}</td><td class="review-eval">${escHtml(p.evalText)}</td><td class="review-best">${p.best ? "Best move" : "Best: " + escHtml(p.bestSan)}</td></tr>`).join("");
  setOverlay(
    `<div class="review-head"><h2>Game Review</h2><span class="review-sub">${plies.length} moves analysed</span></div>
     <div class="review-wrap">
       <div class="review-summary">${summary("White", white, wa, "w")}${summary("Black", black, ba, "b")}</div>
       <div class="report-card">
         <div class="rc-head"><h3>Report Card</h3><span>Openings · Tactics · Strategy · Endgames</span></div>
         <div class="rc-grid">${reportCardHtml("White", "w", white, wa)}${reportCardHtml("Black", "b", black, ba)}</div>
       </div>
       <div class="review-coach"><span class="coach-av" style="background:${persona.accent}26"><img src="vendor/pieces/${persona.avatar}.svg" alt="${escHtml(persona.name)}"></span><p><strong>${escHtml(persona.name)} (${escHtml(persona.title)}):</strong> ${escHtml(coachNote)}</p></div>
       <svg class="review-spark" viewBox="0 0 100 76" preserveAspectRatio="none" role="img" aria-label="Evaluation graph"><line class="mid" x1="0" y1="38" x2="100" y2="38"/><polygon class="eval-area" points="${areaPts}"/><polyline class="eval-line" points="${pts}"/></svg>
       <div class="review-layout">
         <div class="review-board-wrap" id="review-board-wrap"></div>
         <div class="review-scroll"><table class="review-table"><thead><tr><th>Move</th><th>Verdict</th><th>Eval</th><th>Best</th></tr></thead><tbody>${rows}</tbody></table></div>
       </div>
       <div class="row"><button id="review-close" class="primary">Close</button></div>
     </div>`,
    (modal) => {
      const boardWrap = modal.querySelector("#review-board-wrap");
      const trs = [...modal.querySelectorAll(".review-row")];
      const show = (idx) => {
        const p = plies[idx];
        if (!p || !boardWrap) return;
        trs.forEach((tr) => tr.classList.toggle("sel", Number(tr.dataset.i) === idx));
        boardWrap.innerHTML = reviewBoardHtml(p.fen, p.from, p.to);
      };
      trs.forEach((tr) => {
        const idx = Number(tr.dataset.i);
        tr.onclick = () => show(idx);
        tr.onkeydown = (ev) => {
          if (ev.key === "Enter" || ev.key === " ") { ev.preventDefault(); show(idx); }
        };
      });
      if (trs.length) show(0);
      modal.querySelector("#review-close").onclick = closeOverlay;
    },
    "modal-review"
  );
}

async function runGameReview() {
  if (state.reviewBusy) return;
  if (state.mode === "puzzle") {
    setStatus("Game Review isn't available in puzzle mode.", "warn");
    return;
  }
  const hist = chess.history({ verbose: true });
  if (!hist.length) {
    setStatus("Play a few moves before running Game Review.", "warn");
    return;
  }
  const key = reviewKey();
  const cached = state.reviewCache && state.reviewCache.key === key ? state.reviewCache.data : null;
  if (cached) {
    showReviewModal(cached);
    return;
  }
  const gen = state.gen;
  const runId = ++state.reviewRun;
  state.reviewBusy = true;
  syncReviewButtons();
  const cancelReview = () => {
    // Any dismissal (Cancel, Escape, backdrop) must stop the run so the
    // finishing analysis cannot reopen the review modal later.
    if (state.reviewRun === runId) {
      state.reviewRun += 1;
      state.reviewBusy = false;
      syncReviewButtons();
    }
  };
  setOverlay(
    `<h2>Game Review</h2><p class="review-progress" id="review-progress">Starting Stockfish…</p>
     <div class="progress"><i id="review-fill"></i></div>
     <div class="row"><button id="review-cancel" class="secondary">Cancel</button></div>`,
    (modal) => {
      modal.querySelector("#review-cancel").onclick = closeOverlay;
    },
    undefined,
    cancelReview
  );
  try {
    const data = await analyseGame(gen, runId, (i, n) => {
      const progress = $("#review-progress");
      if (progress) progress.textContent = `Analysing position ${i + 1} / ${n}…`;
      const fill = $("#review-fill");
      if (fill) fill.style.width = `${Math.round((i / n) * 100)}%`;
    });
    if (!data) return;
    state.reviewCache = { key, data };
    showReviewModal(data);
    setStatus(`Game review complete — White ${data.wa.toFixed(0)}% · Black ${data.ba.toFixed(0)}%`, "ok");
  } catch (err) {
    if (state.reviewRun === runId && gen === state.gen) {
      const p = $("#review-progress");
      if (p) p.textContent = "Review failed: " + err.message;
      setStatus("Game review failed: " + err.message, "err");
    }
  } finally {
    if (state.reviewRun === runId) {
      state.reviewBusy = false;
      syncReviewButtons();
    }
  }
}

async function autoReviewAfterGame(gen) {
  if (!state.settings.autoAnalyse || state.reviewBusy) return;
  const hist = chess.history({ verbose: true });
  if (!hist.length) return;
  const key = reviewKey();
  const runId = ++state.reviewRun;
  state.reviewBusy = true;
  syncReviewButtons();
  const setBox = (status, pct) => {
    const st = $("#auto-review-status");
    if (st) st.textContent = status;
    const fill = $("#auto-review-fill");
    if (fill && pct != null) fill.style.width = `${pct}%`;
  };
  try {
    const data = await analyseGame(gen, runId, (i, n) => {
      setBox(`Analysing position ${i + 1} / ${n}…`, Math.round((i / n) * 100));
    });
    if (!data) return;
    state.reviewCache = { key, data };
    setBox("Analysis complete", 100);
    const box = $("#auto-review-box");
    if (box) {
      box.classList.add("done");
      const scores = $("#auto-review-scores");
      if (scores) scores.innerHTML = autoScoreHtml(data);
    }
    const btn = $("#ov-review");
    if (btn) btn.disabled = false;
  } catch (err) {
    setBox("Auto analysis failed — tap Game Review to retry");
    const btn = $("#ov-review");
    if (btn) btn.disabled = false;
  } finally {
    if (state.reviewRun === runId) {
      state.reviewBusy = false;
      syncReviewButtons();
    }
  }
}

// ── export / import ──────────────────────────────────────────────────────
function buildPgn() {
  const hist = chess.history();
  let out = "";
  for (let i = 0; i < hist.length; i += 2) {
    out += `${i / 2 + 1}. ${hist[i]}${hist[i + 1] ? " " + hist[i + 1] : ""} `;
  }
  const clean = (s) => String(s).replace(/"/g, "");
  let white = "Player";
  let black = "Player";
  if (state.mode === "battle") {
    white = botAt(state.battleWhite).name;
    black = botAt(state.battleBlack).name;
  } else if (state.mode === "bot" || state.mode === "blind") {
    if (state.humanSide === "w") black = botAt(state.botIdx).name;
    else white = botAt(state.botIdx).name;
  } else if (state.mode === "kilo") {
    const name = `Kilo${state.kiloModel ? " (" + state.kiloModel + ")" : ""}`;
    if (state.kiloSide === "w") black = name;
    else white = name;
  }
  let result = "*";
  if (chess.isCheckmate()) result = chess.turn() === "w" ? "0-1" : "1-0";
  else if (chess.isStalemate() || chess.isInsufficientMaterial() || chess.isThreefoldRepetition() || chess.isDraw()) result = "1/2-1/2";
  const setup = state.startFen && state.startFen !== START_FEN
    ? `[SetUp "1"]\n[FEN "${state.startFen}"]\n`
    : "";
  return `[Event "PlusaChess Web"]\n[Site "Browser"]\n[Date "${new Date().toISOString().slice(0, 10)}"]\n[White "${clean(white)}"]\n[Black "${clean(black)}"]\n[Result "${result}"]\n${setup}\n${out.trim()} ${result}`.trim() + "\n";
}
function showPgn() {
  const pgn = buildPgn();
  setOverlay(
    `<h2>PGN</h2><textarea class="export" id="ov-text" readonly></textarea>
     <div class="row"><button class="primary" id="ov-copy">Copy</button><button id="ov-close">Close</button></div>`,
    (modal) => {
      const ta = modal.querySelector("#ov-text");
      ta.value = pgn;
      modal.querySelector("#ov-copy").onclick = async () => {
        const btn = modal.querySelector("#ov-copy");
        try {
          await navigator.clipboard.writeText(pgn);
          btn.textContent = "Copied";
          setStatus("PGN copied.", "ok");
        } catch {
          ta.select();
          btn.textContent = "Press Ctrl+C";
        }
      };
      modal.querySelector("#ov-close").onclick = closeOverlay;
    }
  );
}
function showFen() {
  const fen = chess.fen();
  setOverlay(
    `<h2>FEN</h2><textarea class="export" id="ov-text" readonly></textarea>
     <div class="row"><button class="primary" id="ov-copy">Copy</button><button id="ov-close">Close</button></div>`,
    (modal) => {
      const ta = modal.querySelector("#ov-text");
      ta.value = fen;
      modal.querySelector("#ov-copy").onclick = async () => {
        const btn = modal.querySelector("#ov-copy");
        try {
          await navigator.clipboard.writeText(fen);
          btn.textContent = "Copied";
          setStatus("FEN copied.", "ok");
        } catch {
          ta.select();
          btn.textContent = "Press Ctrl+C";
        }
      };
      modal.querySelector("#ov-close").onclick = closeOverlay;
    }
  );
}
function loadGameFrom(raw, isPgn) {
  // Validate on a scratch board first so a bad paste cannot corrupt the game.
  const next = new Chess();
  if (isPgn) next.loadPgn(raw);
  else next.load(raw);
  state.gen += 1;
  chess.load(new Chess().fen());
  if (isPgn) chess.loadPgn(raw);
  else chess.load(raw);
  const headers = isPgn && chess.header ? chess.header() : {};
  state.startFen = headers.FEN || (isPgn ? START_FEN : chess.fen());
  state.mode = "pvp";
  $$("#modes button").forEach((b) => {
    const active = b.dataset.mode === "pvp";
    b.classList.toggle("active", active);
    b.setAttribute("aria-selected", active ? "true" : "false");
  });
  state.gameOver = false;
  state.busy = false;
  state.battleRunning = false;
  state.blind = false;
  state.selected = null;
  state.orientation = "w";
  state.redo = [];
  const hist = chess.history({ verbose: true });
  const last = hist[hist.length - 1];
  state.lastMove = last ? { from: last.from, to: last.to } : null;
  state.hint = null;
  state.viewPly = null;
  state.games = {};
  stopClock(true);
  clearAnnotations();
  clearTimeout(state.chatTimer);
  setChat("");
  resetAnalysis();
  closeOverlay();
  renderAll();
  setStatus("Position loaded.");
  checkGameOver();
  if (!state.gameOver) scheduleAutoAnalyse();
}

function showImport() {
  setOverlay(
    `<h2>Import FEN or PGN</h2><textarea class="export" id="ov-text" placeholder="Paste FEN or PGN…"></textarea>
     <p id="ov-err" role="alert" style="color:#ff8a80;font-size:13px;margin:8px 0 0"></p>
     <div class="row"><button class="primary" id="ov-load">Load</button><button id="ov-close">Cancel</button></div>`,
    (modal) => {
      modal.querySelector("#ov-load").onclick = () => {
        const raw = modal.querySelector("#ov-text").value.trim();
        if (!raw) return closeOverlay();
        const isPgn = raw.includes("[") || /(^|\s)\d+\.\s*\S/.test(raw);
        try {
          loadGameFrom(raw, isPgn);
        } catch (err) {
          const em = modal.querySelector("#ov-err");
          if (em) em.textContent = "Invalid FEN/PGN: " + err.message;
          setStatus("Invalid FEN/PGN: " + err.message, "err");
        }
      };
      modal.querySelector("#ov-close").onclick = closeOverlay;
    }
  );
}

function openBoardEditor() {
  const FILES = "abcdefgh";
  const cur = new Chess();
  try { cur.load(chess.fen()); } catch { cur.load(START_FEN); }
  let grid = Array.from({ length: 8 }, () => Array(8).fill(null));
  let turn = "w";
  let castle = new Set(["K", "Q", "k", "q"]);
  let tool = { color: "w", type: "q" };
  const loadIntoEditor = (fen) => {
    const t = new Chess();
    t.load(fen);
    const board = t.board();
    grid = Array.from({ length: 8 }, () => Array(8).fill(null));
    for (let r = 0; r < 8; r++) for (let c = 0; c < 8; c++) {
      const cell = board[r][c];
      if (cell) grid[r][c] = { color: cell.color, type: cell.type };
    }
    const parts = t.fen().split(" ");
    turn = parts[1] === "b" ? "b" : "w";
    castle = new Set(parts[2] && parts[2] !== "-" ? parts[2].split("") : []);
  };
  const gridFen = () => {
    const rows = [];
    for (let r = 0; r < 8; r++) {
      let row = "", empty = 0;
      for (let c = 0; c < 8; c++) {
        const p = grid[r][c];
        if (!p) { empty++; continue; }
        if (empty) { row += empty; empty = 0; }
        row += p.color === "w" ? p.type.toUpperCase() : p.type;
      }
      if (empty) row += empty;
      rows.push(row);
    }
    const rights = ["K", "Q", "k", "q"].filter((x) => castle.has(x)).join("") || "-";
    return `${rows.join("/")} ${turn} ${rights} - 0 1`;
  };
  loadIntoEditor(cur.fen());
  const palette = [
    ["w", "k"], ["w", "q"], ["w", "r"], ["w", "b"], ["w", "n"], ["w", "p"],
    ["b", "k"], ["b", "q"], ["b", "r"], ["b", "b"], ["b", "n"], ["b", "p"],
  ];
  const castleLabels = [["K", "White O-O"], ["Q", "White O-O-O"], ["k", "Black O-O"], ["q", "Black O-O-O"]];
  setOverlay(
    `<h2>Board Editor</h2>
     <div class="ed-wrap">
       <div class="ed-layout">
         <div class="ed-board" id="ed-board" role="grid" aria-label="Editable chess board"></div>
         <div class="ed-controls" id="ed-controls">
           <div><span class="field"><label>Piece palette</label></span>
             <div class="ed-palette" id="ed-palette">
               ${palette.map(([c, t]) => `<button type="button" data-color="${c}" data-type="${t}" title="${c === "w" ? "White" : "Black"} ${t.toUpperCase()}"><img src="vendor/pieces/${c}${t.toUpperCase()}.svg" alt="${c === "w" ? "White" : "Black"} ${t.toUpperCase()}"></button>`).join("")}
               <button type="button" class="trash" data-tool="erase" title="Erase square">⌫</button>
             </div>
           </div>
           <div class="ed-row">
             <label>Side to move <select id="ed-turn"><option value="w">White</option><option value="b">Black</option></select></label>
           </div>
           <div class="ed-row">${castleLabels.map(([v, label]) => `<label><input type="checkbox" data-castle="${v}"> ${label}</label>`).join("")}</div>
           <div class="ed-row">
             <button type="button" id="ed-start" class="secondary">Start position</button>
             <button type="button" id="ed-empty" class="secondary">Empty board</button>
           </div>
           <label class="field"><span>FEN</span><input type="text" id="ed-fen" class="ed-fen" spellcheck="false" autocomplete="off"></label>
           <div class="ed-row">
             <button type="button" id="ed-loadfen" class="secondary">Load FEN</button>
             <button type="button" id="ed-apply" class="primary">Load position</button>
             <button type="button" id="ed-cancel" class="ghost">Cancel</button>
           </div>
           <p id="ed-err" role="alert" style="color:#ff8a80;font-size:13px;margin:0"></p>
         </div>
       </div>
     </div>`,
    (modal) => {
      const boardEl = modal.querySelector("#ed-board");
      const fenEl = modal.querySelector("#ed-fen");
      const errEl = modal.querySelector("#ed-err");
      const turnEl = modal.querySelector("#ed-turn");
      const syncControls = () => {
        turnEl.value = turn;
        for (const cb of modal.querySelectorAll("[data-castle]")) cb.checked = castle.has(cb.dataset.castle);
        fenEl.value = gridFen();
      };
      const renderEd = () => {
        let html = "";
        for (let r = 0; r < 8; r++) for (let c = 0; c < 8; c++) {
          const p = grid[r][c];
          const sq = FILES[c] + (8 - r);
          const light = (r + c) % 2 === 0;
          html += `<div class="sq ${light ? "light" : "dark"}" data-r="${r}" data-c="${c}" data-square="${sq}" role="gridcell">`;
          if (p) html += `<img class="piece ${p.color}" src="vendor/pieces/${p.color}${p.type.toUpperCase()}.svg" alt="${p.color === "w" ? "White" : "Black"} ${p.type.toUpperCase()}">`;
          html += `</div>`;
        }
        boardEl.innerHTML = html;
        for (const el of boardEl.querySelectorAll(".sq")) {
          const r = Number(el.dataset.r), c = Number(el.dataset.c);
          el.onclick = () => {
            grid[r][c] = tool === "erase" ? null : { color: tool.color, type: tool.type };
            errEl.textContent = "";
            renderEd();
          };
          el.oncontextmenu = (e) => {
            e.preventDefault();
            grid[r][c] = null;
            renderEd();
          };
        }
        syncControls();
      };
      const selectPalette = (btn) => {
        for (const b of modal.querySelectorAll("#ed-palette button")) b.classList.toggle("sel", b === btn);
        tool = btn.dataset.tool === "erase" ? "erase" : { color: btn.dataset.color, type: btn.dataset.type };
      };
      for (const btn of modal.querySelectorAll("#ed-palette button")) btn.onclick = () => selectPalette(btn);
      const initialPal = modal.querySelector('#ed-palette button[data-color="w"][data-type="q"]');
      if (initialPal) selectPalette(initialPal);
      turnEl.onchange = () => { turn = turnEl.value; fenEl.value = gridFen(); };
      for (const cb of modal.querySelectorAll("[data-castle]")) {
        cb.onchange = () => {
          if (cb.checked) castle.add(cb.dataset.castle);
          else castle.delete(cb.dataset.castle);
          fenEl.value = gridFen();
        };
      }
      fenEl.oninput = () => { errEl.textContent = ""; };
      modal.querySelector("#ed-start").onclick = () => {
        loadIntoEditor(START_FEN);
        errEl.textContent = "";
        renderEd();
      };
      modal.querySelector("#ed-empty").onclick = () => {
        grid = Array.from({ length: 8 }, () => Array(8).fill(null));
        turn = "w";
        castle = new Set();
        renderEd();
      };
      modal.querySelector("#ed-loadfen").onclick = () => {
        try {
          loadIntoEditor(fenEl.value.trim());
          errEl.textContent = "";
          renderEd();
        } catch (err) {
          errEl.textContent = "Invalid FEN: " + err.message;
        }
      };
      modal.querySelector("#ed-apply").onclick = () => {
        const fen = gridFen();
        try {
          const check = new Chess();
          check.load(fen);
          loadGameFrom(fen, false);
        } catch (err) {
          errEl.textContent = "Invalid position: " + err.message;
        }
      };
      modal.querySelector("#ed-cancel").onclick = closeOverlay;
      renderEd();
    },
    "modal-editor"
  );
}

function flipBoard() {
  state.orientation = state.orientation === "w" ? "b" : "w";
  renderBoard();
}

function openSettings() {
  const s = state.settings;
  setOverlay(
    `<h2>Board settings</h2>
     <div class="settings-grid">
       <div class="settings-row"><label for="set-coords">Show coordinates</label><input id="set-coords" type="checkbox" ${s.showCoords ? "checked" : ""}></div>
       <div class="settings-row"><label for="set-legal">Show legal moves</label><input id="set-legal" type="checkbox" ${s.showLegal ? "checked" : ""}></div>
       <div class="settings-row"><label for="set-last">Highlight last move</label><input id="set-last" type="checkbox" ${s.showLast ? "checked" : ""}></div>
       <div class="settings-row"><label for="set-autoqueen">Auto-queen promotion</label><input id="set-autoqueen" type="checkbox" ${s.autoQueen ? "checked" : ""}></div>
       <div class="settings-row"><label for="set-animate">Piece animations</label><input id="set-animate" type="checkbox" ${s.animate ? "checked" : ""}></div>
       <div class="settings-row"><label for="set-rotate">Rotate board each move (pass &amp; play)</label><input id="set-rotate" type="checkbox" ${s.rotateOnMove ? "checked" : ""}></div>
       <div class="settings-row"><label for="set-focus">Focus mode <small class="setting-note">hide the side panel</small></label><input id="set-focus" type="checkbox" ${s.focusMode ? "checked" : ""}></div>
       <div class="settings-row"><label for="set-sound">Move sounds</label><input id="set-sound" type="checkbox" ${state.soundOn ? "checked" : ""}></div>
       <div class="settings-row"><label for="set-autoanalyse">Auto-analysis <small class="setting-note">live eval + post-game review</small></label><input id="set-autoanalyse" type="checkbox" ${s.autoAnalyse ? "checked" : ""}></div>
       <div class="settings-row"><label for="set-coach">Coach persona</label><select id="set-coach">${COACHES.map((c) => `<option value="${escHtml(c.id)}" ${c.id === s.coachId ? "selected" : ""}>${escHtml(c.name)} — ${escHtml(c.title)}</option>`).join("")}</select></div>
       <div class="settings-row"><label for="set-coach-arrows">Coach arrows <small class="setting-note">hints and threat arrows on the board</small></label><input id="set-coach-arrows" type="checkbox" ${s.coachArrows ? "checked" : ""}></div>
       <div class="settings-row"><label for="set-size">Board size <span id="set-size-val">${s.boardSize}px</span></label><input id="set-size" type="range" min="360" max="820" step="10" value="${s.boardSize}"></div>
     </div>
     <div class="row"><button id="set-reset" class="ghost">Reset defaults</button><button id="ov-close" class="primary">Done</button></div>`,
    (modal) => {
      const bindToggle = (id, key) => {
        const el = modal.querySelector(`#${id}`);
        el.addEventListener("change", () => {
          state.settings[key] = el.checked;
          saveSettings();
          applySettings();
          renderBoard();
        });
      };
      bindToggle("set-coords", "showCoords");
      bindToggle("set-legal", "showLegal");
      bindToggle("set-last", "showLast");
      bindToggle("set-autoqueen", "autoQueen");
      bindToggle("set-animate", "animate");
      bindToggle("set-rotate", "rotateOnMove");
      bindToggle("set-focus", "focusMode");
      modal.querySelector("#set-sound").addEventListener("change", (e) => {
        state.soundOn = e.target.checked;
        try {
          localStorage.setItem("plusachess_sound", state.soundOn ? "1" : "0");
        } catch {}
        syncSoundButton();
      });
      modal.querySelector("#set-autoanalyse").addEventListener("change", (e) => {
        state.settings.autoAnalyse = e.target.checked;
        saveSettings();
        if (!e.target.checked) cancelAutoAnalyse();
        else scheduleAutoAnalyse(100);
      });
      modal.querySelector("#set-coach").addEventListener("change", (e) => {
        state.settings.coachId = e.target.value;
        saveSettings();
        state.coachVerdict = "";
        syncCoachUI();
      });
      modal.querySelector("#set-coach-arrows").addEventListener("change", (e) => {
        state.settings.coachArrows = e.target.checked;
        saveSettings();
        if (!e.target.checked) {
          state.hint = null;
          renderBoard();
        }
      });
      const size = modal.querySelector("#set-size");
      const val = modal.querySelector("#set-size-val");
      size.addEventListener("input", () => {
        state.settings.boardSize = Number(size.value);
        val.textContent = `${size.value}px`;
        saveSettings();
        applySettings();
      });
      modal.querySelector("#set-reset").addEventListener("click", () => {
        state.settings = { showCoords: true, showLegal: true, showLast: true, autoQueen: false, animate: true, boardSize: 640, focusMode: false, rotateOnMove: false, autoAnalyse: true, coach: false, coachId: "nora", coachArrows: true, timeControl: "10+0" };
        saveSettings();
        applySettings();
        const ts = $("#time-select");
        if (ts) ts.value = state.settings.timeControl;
        // Never wipe the clocks of a game already in progress.
        if (!chess.history().length || state.gameOver) initClocks();
        closeOverlay();
        state.coachSeq += 1;
        state.coachMsg = "";
        state.coachVerdict = "";
        renderAll();
        scheduleAutoAnalyse();
      });
      modal.querySelector("#ov-close").addEventListener("click", closeOverlay);
    }
  );
}

function openHelp() {
  const touch = typeof window.matchMedia === "function" && window.matchMedia("(pointer: coarse)").matches;
  const shortcuts = [
    ["F", "Flip board"],
    ["←", "Undo move"],
    ["→", "Redo move"],
    ["Home / End", "Jump to start / latest position"],
    ["PageUp / PageDown", "Step back / forward through moves"],
    ["H", "Hint (Stockfish)"],
    ["L", "Analyse position"],
    ["C", "Toggle Coach"],
    ["S", "Toggle move sounds"],
    ["Q / R / B / N", "Choose promotion piece"],
    ["Esc", "Close dialogs / clear arrows"],
    ["?", "Show this help"],
  ];
  setOverlay(
    `<h2>How to play</h2>
     <ol class="help-steps">
       <li><strong>Pick a mode</strong> from the left menu: Pass &amp; Play, VS Bot, Battle, Kilo AI, Puzzles, Learn or Blindfold. Turn on <strong>Coach</strong> (or press <kbd>C</kbd>) for move-by-move Stockfish feedback — click the coach avatar (or Settings → Coach persona) to pick from five coaches, each with their own look and voice. <strong>Hint</strong> gives a nudge and reveals the move on a second press; <strong>Threat</strong> shows the move your opponent is eyeing.</li>
       <li><strong>Move a piece:</strong> tap or click it, then tap a highlighted square. You can drag pieces too.</li>
       <li><strong>Use the game buttons:</strong> New, Flip, Undo, Redo, Hint, Analyse, Review and Resign — in the right panel on desktop and the bottom bar on phones.</li>
       <li><strong>Type a move</strong> in the move box if you prefer: <code>e2e4</code> or <code>Nf3</code>, then press Play.</li>
       <li><strong>Time control &amp; review:</strong> pick a clock preset (1+0 Bullet through 30+0 Classical) in the setup row — clocks start with the game (White's clock runs first) and increment after each move. Click any move in the list (or use Home/End/PageUp/PageDown) to preview that position without leaving the game; Live or End returns to the current board. The opening name appears in the pill bar as you play.</li>
     </ol>
     <h2 style="margin-top:1rem">${touch ? "Touch controls" : "Keyboard & mouse"}</h2>
     ${touch
       ? `<p class="hint-line">Tap a piece then a highlighted square. Use the bottom bar for Undo, Flip, Hint and more. Promoting a pawn opens a picker — or type the move (e7e8q) in the move box.</p>`
       : `<div class="shortcut-grid">${shortcuts.map(([k, d]) => `<kbd>${k}</kbd><span>${d}</span>`).join("")}</div>
          <p class="hint-line" style="margin-top:.8rem">Drag pieces to move · right-click drag draws arrows (Ctrl red, Alt blue, Shift green) · right-click a square highlights it.</p>`}
     <div class="row"><button id="ov-close" class="primary">Got it</button></div>`,
    (modal) => {
      modal.querySelector("#ov-close").addEventListener("click", closeOverlay);
    }
  );
}

// ── undo / redo / resign ─────────────────────────────────────────────────
function undoPuzzleMove() {
  const p = PUZZLES[state.puzzleIdx];
  if (!p) return;
  state.gen += 1;
  const step = Math.max(0, state.puzzleStep - (state.puzzleStep % 2 === 1 ? 1 : 2));
  chess.load(p.fen);
  let last = null;
  for (let i = 0; i < step; i++) {
    const mv = uciToMove(p.solution[i]);
    if (!mv) break;
    const legal = findLegal(mv.from, mv.to, mv.promotion);
    if (!legal) break;
    const promotion = mv.promotion || legal.promotion || undefined;
    try {
      last = chess.move({ from: mv.from, to: mv.to, ...(promotion ? { promotion } : {}) }) || last;
    } catch {
      break;
    }
  }
  state.puzzleStep = step;
  state.lastMove = last ? { from: last.from, to: last.to } : null;
  state.selected = null;
  state.hint = null;
  state.redo = [];
  state.busy = false;
  state.gameOver = false;
  clearAnnotations();
  resetAnalysis();
  renderAll();
  savePuzzleSession();
  setStatus(step === 0 ? `${p.title} — find the move.` : "Move taken back — your move.", "ok");
}
function undoMove() {
  if (!canUndoMove()) return;
  if (state.mode === "puzzle") {
    undoPuzzleMove();
    return;
  }
  if (state.mode === "learn") return;
  state.gen += 1;
  const moves = [];
  const pop = () => {
    const hist = chess.history({ verbose: true });
    if (!hist.length) return;
    const last = hist[hist.length - 1];
    moves.push({ from: last.from, to: last.to, promotion: last.promotion });
    chess.undo();
  };
  const hc = humanColorFor();
  pop();
  if (hc) {
    let guard = 0;
    while (chess.history().length && chess.turn() !== hc && guard++ < 4) pop();
  }
  state.redo.push(...moves.reverse());
  state.lastMove = null;
  state.hint = null;
  state.viewPly = null;
  clearAnnotations();
  resetAnalysis();
  state.gameOver = false;
  state.selected = null;
  renderAll();
  setStatus("Move undone.");
  scheduleAutoAnalyse();
  scheduleTurn();
}
function redoMove() {
  if (!state.redo.length || state.busy || state.mode === "battle" || state.mode === "puzzle" || state.mode === "learn") return;
  if (state.gameOver) return;
  state.gen += 1;
  const hc = humanColorFor();
  let steps = hc ? 2 : 1;
  while (state.redo.length && steps > 0) {
    const mv = state.redo.shift();
    let m = null;
    try {
      m = chess.move(mv);
    } catch {
      break;
    }
    if (!m) break;
    state.lastMove = { from: m.from, to: m.to };
    steps -= 1;
    if (hc && chess.turn() === hc) break;
  }
  state.selected = null;
  state.hint = null;
  state.viewPly = null;
  clearAnnotations();
  resetAnalysis();
  renderAll();
  checkGameOver();
  if (!state.gameOver) {
    scheduleAutoAnalyse();
    scheduleTurn();
  }
}
function resign() {
  if (state.gameOver || state.mode === "battle" || state.mode === "puzzle" || state.mode === "learn") return;
  state.gen += 1;
  state.gameOver = true;
  state.busy = false;
  state.battleRunning = false;
  stopClock();
  const hc = humanColorFor();
  let winner;
  if (hc) winner = hc === "w" ? "Black" : "White";
  else winner = chess.turn() === "w" ? "Black" : "White";
  if (state.mode === "bot" || state.mode === "blind") {
    const bot = botAt(state.botIdx);
    speakBot(bot, "win");
  }
  renderAll();
  setStatus(`${winner} wins by resignation.`, "warn");
  showGameOver(`${winner} wins by resignation`, "You resigned.");
}

// ── wiring ───────────────────────────────────────────────────────────────
function populateSelectors() {
  const opts = BOTS.map((b, i) => `<option value="${i}">${b.name} — ${b.elo ? "Elo " + b.elo : "random"} · ${b.desc}</option>`).join("");
  for (const id of ["#bot-select", "#battle-white", "#battle-black"]) {
    $(id).innerHTML = opts;
  }
  populateKiloSelect();
  const ts = $("#time-select");
  if (ts) {
    ts.innerHTML = TIME_CONTROLS.map((t) => `<option value="${t.id}">${escHtml(t.label)}</option>`).join("");
    ts.value = state.settings.timeControl;
  }
  $("#bot-select").value = String(state.botIdx);
  $("#battle-white").value = String(state.battleWhite);
  $("#battle-black").value = String(state.battleBlack);
  const puz = PUZZLES.map(
    (p, i) => `<option value="${i}">#${i + 1} · ${p.tier}${state.puzzleSolved.has(i) ? " ✓" : ""}</option>`
  ).join("");
  $("#puzzle-select").innerHTML = puz;
  $("#puzzle-select").value = String(state.puzzleIdx);
  const learn = CHALLENGES.map(
    (c, i) => `<option value="${i}">#${i + 1} · ${escHtml(c.track)} · ${escHtml(c.title)}${state.learnSolved.has(i) ? " ✓" : ""}</option>`
  ).join("");
  $("#learn-select").innerHTML = learn;
  $("#learn-select").value = String(state.learnIdx);
}

function wireEvents() {
  const closeNav = () => {
    document.body.classList.remove("nav-open");
    const menu = $("#btn-menu");
    if (menu) {
      menu.setAttribute("aria-expanded", "false");
      menu.setAttribute("aria-label", "Open menu");
    }
  };
  $$("#modes button[data-mode]").forEach((b) =>
    b.addEventListener("click", () => {
      setMode(b.dataset.mode);
      closeNav();
    })
  );
  const coachNav = $("#btn-nav-coach");
  if (coachNav) {
    coachNav.addEventListener("click", () => {
      closeNav();
      enableCoach();
    });
  }
  $("#btn-menu").addEventListener("click", () => {
    const open = document.body.classList.toggle("nav-open");
    $("#btn-menu").setAttribute("aria-expanded", open ? "true" : "false");
    $("#btn-menu").setAttribute("aria-label", open ? "Close menu" : "Open menu");
  });
  $("#nav-backdrop").addEventListener("click", closeNav);
  $$(".nav-rail [data-proxy]").forEach((btn) =>
    btn.addEventListener("click", () => {
      closeNav();
      const target = $(btn.dataset.proxy);
      if (target) target.click();
    })
  );
  $("#btn-nav-analyse").addEventListener("click", () => {
    closeNav();
    $("#btn-analyse").click();
  });
  $("#btn-nav-review").addEventListener("click", () => {
    closeNav();
    $("#btn-review2").click();
  });
  $("#btn-nav-import").addEventListener("click", () => {
    closeNav();
    $("#btn-import").click();
  });
  $("#btn-nav-editor").addEventListener("click", () => {
    closeNav();
    openBoardEditor();
  });
  $("#btn-sound").addEventListener("click", () => {
    state.soundOn = !state.soundOn;
    try {
      localStorage.setItem("plusachess_sound", state.soundOn ? "1" : "0");
    } catch {}
    syncSoundButton();
    playSound("move");
  });
  try {
    const snd = localStorage.getItem("plusachess_sound");
    if (snd !== null) state.soundOn = snd === "1";
  } catch {}
  syncSoundButton();
  $("#board").addEventListener("pointerdown", onBoardPointerDown);
  $("#board").addEventListener("contextmenu", (e) => e.preventDefault());
  $("#board").addEventListener(
    "click",
    (e) => {
      if (suppressClick) {
        suppressClick = false;
        e.stopPropagation();
        e.preventDefault();
      }
    },
    true
  );
  $("#theme").addEventListener("change", (e) => {
    document.documentElement.setAttribute("data-theme", e.target.value);
    try {
      localStorage.setItem("plusachess_theme", e.target.value);
    } catch {}
  });
  try {
    const th = localStorage.getItem("plusachess_theme");
    if (th && THEMES.includes(th)) {
      $("#theme").value = th;
      document.documentElement.setAttribute("data-theme", th);
    } else {
      document.documentElement.setAttribute("data-theme", "green");
    }
  } catch {}
  $("#time-select").addEventListener("change", (e) => {
    state.settings.timeControl = timeControlById(e.target.value).id;
    saveSettings();
    if (CLOCK_MODES.has(state.mode) && !state.gameOver && !chess.history().length) {
      initClocks();
      setStatus(`Time control set to ${timeControlById(state.settings.timeControl).label}.`);
    } else if (CLOCK_MODES.has(state.mode) && !state.gameOver) {
      setStatus("Time control applies to the next game.", "warn");
    }
    renderClocks();
  });
  $$("#move-nav button").forEach((btn) =>
    btn.addEventListener("click", () => {
      const action = btn.dataset.moveNav;
      if (action === "first") goToPly(0);
      else if (action === "prev") stepPly(-1);
      else if (action === "next") stepPly(1);
      else goToPly(null);
    })
  );
  $("#bot-select").addEventListener("change", (e) => {
    state.botIdx = Number(e.target.value);
    if (state.mode === "bot" || state.mode === "blind") newGame();
  });
  $("#side-select").addEventListener("change", (e) => {
    state.humanSide = e.target.value;
    if (state.mode === "bot" || state.mode === "blind") newGame();
  });
  $("#kilo-model").addEventListener("change", (e) => {
    state.kiloModel = e.target.value;
    if (state.mode === "kilo") renderStatus();
  });
  $("#kilo-side").value = state.kiloSide;
  $("#kilo-side").addEventListener("change", (e) => {
    state.kiloSide = e.target.value;
    if (state.mode === "kilo") newGame();
  });
  $("#btn-kilo-refresh").addEventListener("click", () => loadKiloModels(true));
  $("#battle-white").addEventListener("change", (e) => {
    state.battleWhite = Number(e.target.value);
    if (state.mode === "battle" && !state.battleRunning) renderAll();
  });
  $("#battle-black").addEventListener("change", (e) => {
    state.battleBlack = Number(e.target.value);
    if (state.mode === "battle" && !state.battleRunning) renderAll();
  });
  $("#btn-battle").addEventListener("click", startBattle);
  $("#mobile-bar").addEventListener("click", (e) => {
    const btn = e.target.closest("button[data-proxy]");
    if (!btn || btn.disabled) return;
    const target = $(btn.dataset.proxy);
    if (target) target.click();
  });
  $("#puzzle-select").addEventListener("change", (e) => {
    startPuzzle(Number(e.target.value));
  });
  $("#btn-puzzle-restart").addEventListener("click", () => {
    if (state.mode === "puzzle") startPuzzle(state.puzzleIdx, false);
  });
  $("#btn-puzzle-next").addEventListener("click", startNextPuzzle);
  $("#learn-select").addEventListener("change", (e) => {
    startLearn(Number(e.target.value));
  });
  $("#btn-learn-restart").addEventListener("click", () => {
    if (state.mode === "learn") startLearn(state.learnIdx);
  });
  $("#btn-learn-next").addEventListener("click", startNextLearn);
  const coachToggle = $("#coach-toggle");
  if (coachToggle) {
    coachToggle.addEventListener("change", (e) => {
      state.settings.coach = e.target.checked;
      saveSettings();
      state.coachSeq += 1;
      state.coachMsg = "";
      state.coachVerdict = "";
      syncCoachUI();
    });
  }
  const coachTipBtn = $("#btn-coach-tip");
  if (coachTipBtn) coachTipBtn.addEventListener("click", coachTip);
  const coachThreatBtn = $("#btn-coach-threat");
  if (coachThreatBtn) coachThreatBtn.addEventListener("click", coachThreat);
  const coachAvatarBtn = $("#coach-avatar");
  if (coachAvatarBtn) coachAvatarBtn.addEventListener("click", openCoachPicker);
  $("#btn-new").addEventListener("click", () => {
    if (state.mode === "puzzle") startNextPuzzle();
    else if (state.mode === "learn") startNextLearn();
    else newGame();
  });
  $("#btn-flip").addEventListener("click", flipBoard);
  $("#btn-settings").addEventListener("click", openSettings);
  $("#btn-help").addEventListener("click", openHelp);
  $("#btn-focus").addEventListener("click", () => {
    state.settings.focusMode = !state.settings.focusMode;
    saveSettings();
    applySettings();
  });
  $("#btn-undo").addEventListener("click", undoMove);
  $("#btn-redo").addEventListener("click", redoMove);
  $("#btn-hint").addEventListener("click", runHint);
  $("#btn-analyse").addEventListener("click", runAnalyse);
  $("#btn-review").addEventListener("click", runGameReview);
  $("#btn-review2").addEventListener("click", runGameReview);
  $("#btn-resign").addEventListener("click", resign);
  $("#btn-move").addEventListener("click", submitTypedMove);
  $("#move-input").addEventListener("keydown", (e) => {
    if (e.key === "Enter") {
      e.preventDefault();
      submitTypedMove();
    }
  });
  $("#btn-pgn").addEventListener("click", showPgn);
  $("#btn-fen").addEventListener("click", showFen);
  $("#btn-import").addEventListener("click", showImport);
  $("#btn-editor").addEventListener("click", openBoardEditor);
  $("#btn-copy").addEventListener("click", async () => {
    try {
      await navigator.clipboard.writeText(buildPgn());
      setStatus("PGN copied.", "ok");
    } catch {
      setStatus("Clipboard unavailable — use PGN and copy manually.", "warn");
    }
  });
  $("#overlay").addEventListener("click", (e) => {
    if (e.target.id === "overlay") closeOverlay();
  });
  document.addEventListener("keydown", (e) => {
    if ($("#overlay").classList.contains("show")) {
      if (e.key === "Escape") {
        e.preventDefault();
        closeOverlay();
        return;
      }
      if (e.key === "Tab") {
        // Keep focus inside the dialog while it is open.
        const modal = $("#modal");
        const items = Array.from(modal.querySelectorAll(FOCUSABLE_SEL)).filter((el) => el.offsetParent !== null);
        if (items.length) {
          const first = items[0];
          const last = items[items.length - 1];
          if (e.shiftKey && (document.activeElement === first || document.activeElement === modal)) {
            e.preventDefault();
            last.focus();
          } else if (!e.shiftKey && document.activeElement === last) {
            e.preventDefault();
            first.focus();
          }
        }
        return;
      }
      const promoBtn = $("#modal .promo button");
      if (promoBtn) {
        const key = e.key.toLowerCase();
        const btn = $(`#modal .promo button[data-p="${key}"]`);
        if (btn) {
          e.preventDefault();
          btn.click();
        }
      }
      return;
    }
    const tag = e.target && e.target.tagName ? e.target.tagName.toLowerCase() : "";
    if (tag === "input" || tag === "textarea" || tag === "select") return;
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    if (e.key === "Escape") {
      if (document.body.classList.contains("nav-open")) {
        closeNav();
      } else if (state.arrows.length || state.highlights.size) {
        clearAnnotations();
        renderBoard();
      }
      return;
    }
    if (e.key === "?") {
      e.preventDefault();
      openHelp();
      return;
    }
    switch (e.key.toLowerCase()) {
      case "f":
        e.preventDefault();
        flipBoard();
        break;
      case "arrowleft":
        e.preventDefault();
        undoMove();
        break;
      case "arrowright":
        e.preventDefault();
        redoMove();
        break;
      case "home":
        e.preventDefault();
        goToPly(0);
        break;
      case "end":
        e.preventDefault();
        goToPly(null);
        break;
      case "pageup":
        e.preventDefault();
        stepPly(-1);
        break;
      case "pagedown":
        e.preventDefault();
        stepPly(1);
        break;
      case "h":
        if (!$("#btn-hint").disabled) runHint();
        break;
      case "l":
        if (!$("#btn-analyse").disabled) runAnalyse();
        break;
      case "s":
        $("#btn-sound").click();
        break;
      case "c":
        state.settings.coach = !state.settings.coach;
        saveSettings();
        state.coachSeq += 1;
        state.coachMsg = "";
        state.coachVerdict = "";
        syncCoachUI();
        break;
      default:
        break;
    }
  });
}

function maybeShowWelcome() {
  try {
    if (localStorage.getItem("plusachess_seen_welcome") === "1") return;
    localStorage.setItem("plusachess_seen_welcome", "1");
  } catch {
    /* ignore */
  }
  setOverlay(
    `<h2>Welcome to PlusaChess</h2>
     <p class="hint-line" style="margin-top:0">Pick a mode, then tap a piece and a highlighted square to move.</p>
     <div class="welcome-grid">
       <button class="mode-card primary" data-mode-start="pvp"><svg class="ic"><use href="#i-users"/></svg><strong>Pass &amp; Play</strong><span>Two players, one screen</span></button>
       <button class="mode-card" data-mode-start="bot"><svg class="ic"><use href="#i-cpu"/></svg><strong>VS Bot</strong><span>Play Stockfish</span></button>
       <button class="mode-card" data-mode-start="puzzle"><svg class="ic"><use href="#i-puzzle"/></svg><strong>Puzzles</strong><span>Solve tactical positions</span></button>
       <button class="mode-card" data-mode-start="learn"><svg class="ic"><use href="#i-book"/></svg><strong>Learn</strong><span>Guided challenges</span></button>
       <button class="mode-card" data-coach-start="1"><svg class="ic"><use href="#i-coach"/></svg><strong>Play with Coach</strong><span>Live move feedback</span></button>
       <button class="mode-card" data-mode-start="blind"><svg class="ic"><use href="#i-eye-off"/></svg><strong>Blindfold</strong><span>Type your moves</span></button>
     </div>
     <div class="row" style="margin-top:.8rem"><button id="ov-close" class="primary">Let's play</button></div>`,
    (modal) => {
      modal.querySelector("#ov-close").addEventListener("click", closeOverlay);
      modal.querySelectorAll("[data-mode-start]").forEach((b) =>
        b.addEventListener("click", () => {
          closeOverlay();
          setMode(b.dataset.modeStart);
        })
      );
      modal.querySelectorAll("[data-coach-start]").forEach((b) =>
        b.addEventListener("click", () => {
          closeOverlay();
          enableCoach();
        })
      );
    }
  );
}

// boot
populateSelectors();
wireEvents();
applySettings();
initClocks();
renderAll();
updateEngineBadge();
maybeShowWelcome();
// Warm up Stockfish in the background so the first bot move/hint is instant.
ensureEngine();
scheduleAutoAnalyse(700);
