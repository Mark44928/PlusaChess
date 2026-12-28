// Browser bridge to the vendored Stockfish (UCI over a Web Worker).
// Every search is serialized: Stockfish is single-threaded here, so concurrent
// requests queue instead of interleaving their bestmove lines.

export class Stockfish {
  constructor(url = "vendor/stockfish.js") {
    this.url = url;
    this.worker = null;
    this.ready = false;
    this.chain = Promise.resolve();
    this.waiters = [];
    this.evalScore = null;
    this.options = {};
    this.onError = null;
    this.onEval = null;
  }

  _setOption(name, value) {
    const text = String(value);
    if (this.options[name] === text) return;
    this.options[name] = text;
    this._post(`setoption name ${name} value ${text}`);
  }

  _post(msg) {
    if (!this.worker) return;
    this.worker.postMessage(msg);
  }

  _hardReset() {
    this.ready = false;
    this.options = {};
    this._initPromise = null;
    const worker = this.worker;
    this.worker = null;
    const pending = this.waiters.slice();
    this.waiters = [];
    for (const w of pending) {
      try { w.reject?.(new Error("Stockfish restarted")); } catch { /* ignore */ }
    }
    if (worker) {
      try { worker.terminate(); } catch { /* ignore */ }
    }
  }

  _onMessage(raw) {
    const text = typeof raw === "string" ? raw : raw && raw.data ? raw.data : "";
    if (!text) return;
    if (text.startsWith("info ") && text.includes("score ")) {
      const m = text.match(/score (cp|mate) (-?\d+)/);
      if (m) {
        this.evalScore = m[1] === "mate" ? { mate: Number(m[2]) } : { cp: Number(m[2]) };
        if (this.onEval) {
          try {
            this.onEval(this.evalScore);
          } catch {
            /* ignore listener errors */
          }
        }
      }
    }
    const pending = this.waiters.slice();
    for (const w of pending) {
      if (w.test(text)) {
        this.waiters = this.waiters.filter((x) => x !== w);
        w.resolve(text);
      }
    }
  }

  _waitFor(test, timeoutMs = 120000) {
    return new Promise((resolve, reject) => {
      const waiter = {
        test,
        resolve: (text) => {
          clearTimeout(timer);
          resolve(text);
        },
        reject: (err) => {
          clearTimeout(timer);
          reject(err);
        },
      };
      const timer = setTimeout(() => {
        this.waiters = this.waiters.filter((x) => x !== waiter);
        reject(new Error("Stockfish timed out"));
      }, timeoutMs);
      this.waiters.push(waiter);
    });
  }

  init() {
    if (this.ready) return Promise.resolve();
    if (this._initPromise) return this._initPromise;
    this._initPromise = this._init().finally(() => {
      this._initPromise = null;
    });
    return this._initPromise;
  }

  async _init() {
    if (this.worker) {
      try {
        this.worker.terminate();
      } catch {
        /* ignore */
      }
    }
    const worker = new Worker(this.url);
    this.worker = worker;
    this.options = {};
    this.ready = false;
    worker.onmessage = (event) => this._onMessage(event.data);
    worker.onerror = (err) => {
      this.ready = false;
      for (const w of this.waiters) w.reject?.(new Error("Stockfish worker error"));
      this.waiters = [];
      if (this.worker === worker) this.worker = null;
      try {
        worker.terminate();
      } catch {
        /* ignore */
      }
      if (this.onError) this.onError(err);
    };
    try {
      const uciok = this._waitFor((t) => t.trim() === "uciok", 15000);
      this._post("uci");
      await uciok;
      const readyok = this._waitFor((t) => t.trim() === "readyok", 15000);
      this._post("isready");
      await readyok;
      this.ready = true;
    } catch (err) {
      this.ready = false;
      if (this.worker === worker) this.worker = null;
      try {
        worker.terminate();
      } catch {
        /* ignore */
      }
      throw err;
    }
  }

  async _think(fen, opts) {
    if (opts.eloLimit) {
      this._setOption("UCI_LimitStrength", "true");
      this._setOption("UCI_Elo", Math.max(1320, Math.min(3190, Math.round(opts.elo || 1500))));
    } else {
      this._setOption("UCI_LimitStrength", "false");
      this._setOption("Skill Level", Math.max(0, Math.min(20, Math.round(opts.skill ?? 20))));
    }
    if (opts.threads && opts.threads > 1) this._setOption("Threads", Math.min(4, opts.threads));
    if (opts.hashMb) this._setOption("Hash", Math.min(64, opts.hashMb));
    this.evalScore = null;
    this.onEval = typeof opts.onEval === "function" ? opts.onEval : null;
    const timeoutMs = opts.timeoutMs || 8000;
    const best = this._waitFor((t) => t.startsWith("bestmove "), timeoutMs);
    this._post(`position fen ${fen}`);
    const go = [];
    if (opts.depth) go.push(`depth ${Math.max(1, Math.round(opts.depth))}`);
    if (opts.movetime) go.push(`movetime ${Math.max(50, Math.round(opts.movetime))}`);
    this._post(`go ${go.length ? go.join(" ") : "movetime 500"}`);
    try {
      return await best;
    } catch (err) {
      const timedOut = /timed out/i.test(String(err && err.message));
      try {
        this._post("stop");
      } catch {
        /* ignore */
      }
      if (timedOut) this._hardReset();
      throw err;
    } finally {
      this.onEval = null;
    }
  }

  async bestMove(fen, opts = {}) {
    if (!this.ready) await this.init();
    const run = this.chain.then(async () => {
      const line = await this._think(fen, opts);
      const m = line.match(/^bestmove\s+(\S+)/);
      return {
        uci: m && m[1] && m[1] !== "(none)" ? m[1] : null,
        evalScore: this.evalScore,
      };
    });
    this.chain = run.catch(() => {});
    return run;
  }

  async analyse(fen, opts = {}) {
    const cfg = typeof opts === "number" ? { movetime: 900, timeoutMs: 6000 } : { movetime: 900, timeoutMs: 6000, ...opts };
    return this.bestMove(fen, cfg);
  }
}
