// SPDX-License-Identifier: MIT
// MPC Quest OS Browser Simulator (thin JS host around mpc_quest.wasm)

(function () {
  const SAVE_KEY = "mpc_quest_save_v1";
  const LCD_W = 320;
  const LCD_H = 240;

  // Physical pad index (0..15) -> keyboard key (Row 4 top -> Row 1 bottom)
  const PAD_KEYS = [
    "z", "x", "c", "v", // Row 1 (Pads 1-4, Cyan)
    "a", "s", "d", "f", // Row 2 (Pads 5-8, Amber)
    "q", "w", "e", "r", // Row 3 (Pads 9-12, Magenta)
    "1", "2", "3", "4", // Row 4 (Pads 13-16, Lime)
  ];
  const KEY_TO_PAD = {};
  PAD_KEYS.forEach((k, i) => { KEY_TO_PAD[k] = i; });

  const ROW_BORDERS = ["#00e5ff", "#ffaa00", "#ff33cc", "#55ff44"];
  const DEFAULT_NAMES = [
    "KICK", "SNARE", "CL HAT", "OP HAT",
    "808 KICK", "CLAP", "ALT HAT", "RIDE",
    "LO TOM", "RIMSHOT", "HI TOM", "PERC",
    "Dm9", "G13", "Cmaj9", "A7",
  ];

  let wasm = null;
  let audioCtx = null;
  let audioNode = null;
  let padEls = new Array(16);
  let lastTime = performance.now();

  const canvas = document.getElementById("lcd");
  const ctx = canvas.getContext("2d");
  const imgData = ctx.createImageData(LCD_W, LCD_H);
  const statusEl = document.getElementById("status-line");
  const audioBtn = document.getElementById("btn-audio");

  function setStatus(msg) {
    statusEl.textContent = msg;
  }

  function buildPadGrid() {
    const grid = document.getElementById("pad-grid");
    grid.innerHTML = "";
    // Physical MPC layout: Row 3 (Pads 13-16) on top, Row 0 (Pads 1-4) on bottom
    for (let row = 3; row >= 0; --row) {
      for (let col = 0; col < 4; ++col) {
        const pad = row * 4 + col;
        const el = document.createElement("button");
        el.className = "pad";
        el.dataset.pad = String(pad);
        el.style.borderColor = ROW_BORDERS[row];
        el.innerHTML =
          `<div class="pad-top"><span>P${pad + 1}</span><span class="pad-key">${PAD_KEYS[pad].toUpperCase()}</span></div>` +
          `<div class="pad-name" id="pad-name-${pad}">${DEFAULT_NAMES[pad]}</div>`;

        el.addEventListener("pointerdown", (e) => {
          e.preventDefault();
          ensureAudio();
          el.classList.add("pressed");
          if (wasm) wasm.mq_pad_event(pad, 118, 1);
        });
        const release = () => {
          el.classList.remove("pressed");
          if (wasm) wasm.mq_pad_event(pad, 0, 0);
        };
        el.addEventListener("pointerup", release);
        el.addEventListener("pointerleave", release);
        grid.appendChild(el);
        padEls[pad] = el;
      }
    }
  }

  function ensureAudio() {
    if (audioCtx) {
      if (audioCtx.state === "suspended") audioCtx.resume();
      return;
    }
    const AudioContextCtor = window.AudioContext || window.webkitAudioContext;
    if (!AudioContextCtor) return;
    try {
      audioCtx = new AudioContextCtor({ sampleRate: 44100 });
    } catch (_) {
      audioCtx = new AudioContextCtor();
    }
    const bufSize = 256;
    audioNode = audioCtx.createScriptProcessor(bufSize, 0, 2);
    audioNode.onaudioprocess = (ev) => {
      const outL = ev.outputBuffer.getChannelData(0);
      const outR = ev.outputBuffer.getChannelData(1);
      if (!wasm) {
        outL.fill(0);
        outR.fill(0);
        return;
      }
      wasm.mq_render_audio(bufSize);
      const mem = wasm.memory.buffer;
      const lPtr = wasm.mq_audio_l_ptr();
      const rPtr = wasm.mq_audio_r_ptr();
      outL.set(new Float32Array(mem, lPtr, bufSize));
      outR.set(new Float32Array(mem, rPtr, bufSize));
    };
    audioNode.connect(audioCtx.destination);
    audioBtn.textContent = "Audio Active";
    audioBtn.classList.add("ready");
  }

  function copyBytesToWasm(bytes) {
    const cap = wasm.mq_io_buf_cap();
    const ptr = wasm.mq_io_buf_ptr();
    const len = Math.min(bytes.length, cap);
    new Uint8Array(wasm.memory.buffer, ptr, len).set(bytes.subarray(0, len));
    return len;
  }

  function readIoString(len) {
    const ptr = wasm.mq_io_buf_ptr();
    return new TextDecoder().decode(new Uint8Array(wasm.memory.buffer, ptr, len));
  }

  async function loadCartridgeFromUrl(jsonUrl) {
    try {
      const res = await fetch(jsonUrl);
      if (!res.ok) return false;
      const text = await res.text();
      const bytes = new TextEncoder().encode(text);
      const len = copyBytesToWasm(bytes);
      if (!wasm.mq_load_cartridge(len)) return false;

      // Update pad labels from JSON if present
      try {
        const parsed = JSON.parse(text);
        if (Array.isArray(parsed.kit)) {
          parsed.kit.forEach((k) => {
            const el = document.getElementById(`pad-name-${k.pad}`);
            if (el && k.name) el.textContent = k.name;
          });
        }
      } catch (_) {}

      // Fetch WAV samples for all 24 slots (0..15 playable pads + 16..23 backing instruments)
      const baseDir = jsonUrl.slice(0, jsonUrl.lastIndexOf("/") + 1);
      let loadedWavs = 0;
      for (let p = 0; p < 24; ++p) {
        const pathLen = wasm.mq_get_pad_sample_path(p);
        if (pathLen > 0) {
          const relPath = readIoString(pathLen);
          try {
            const wRes = await fetch(baseDir + relPath);
            if (wRes.ok) {
              const wavBytes = new Uint8Array(await wRes.arrayBuffer());
              const wLen = copyBytesToWasm(wavBytes);
              if (wasm.mq_load_pad_wav(p, wLen)) loadedWavs++;
            }
          } catch (_) {}
        }
      }
      wasm.mq_finalize_kit();
      refreshPadLabels();
      setStatus(`Loaded cartridge (${loadedWavs} studio WAVs + Rhodes backing). Tap any pad or press Space!`);
      return true;
    } catch (_) {
      return false;
    }
  }

  function refreshPadLabels() {
    if (!wasm || !wasm.mq_get_physical_pad_label) return;
    for (let p = 0; p < 16; ++p) {
      const n = wasm.mq_get_physical_pad_label(p);
      const el = document.getElementById(`pad-name-${p}`);
      if (el && n > 0) el.textContent = readIoString(n);
    }
    const lb = document.getElementById("btn-layout");
    if (lb && wasm.mq_get_layout) {
      lb.textContent = wasm.mq_get_layout() === 1 ? "Layout: Mirrored" : "Layout: Standard";
    }
  }

  function restoreSave() {
    const raw = localStorage.getItem(SAVE_KEY);
    if (!raw || !wasm) return;
    const bytes = new TextEncoder().encode(raw);
    const len = copyBytesToWasm(bytes);
    wasm.mq_load_save(len);
    refreshPadLabels();
  }

  function persistSaveIfDirty() {
    if (!wasm || !wasm.mq_consume_save_dirty()) return;
    const len = wasm.mq_export_save();
    if (len > 0) {
      localStorage.setItem(SAVE_KEY, readIoString(len));
    }
  }

  function updatePadLedVisuals() {
    const ptr = wasm.mq_get_pad_leds();
    const leds = new Uint8Array(wasm.memory.buffer, ptr, 48);
    for (let p = 0; p < 16; ++p) {
      const r = leds[p * 3 + 0];
      const g = leds[p * 3 + 1];
      const b = leds[p * 3 + 2];
      const el = padEls[p];
      if (!el) continue;
      const lum = Math.max(r, g, b);
      if (lum > 10) {
        el.style.background = `rgb(${Math.min(255, 24 + r * 0.72)}, ${Math.min(255, 28 + g * 0.72)}, ${Math.min(255, 36 + b * 0.72)})`;
        el.style.boxShadow = `0 0 ${Math.round(lum / 12)}px rgba(${r}, ${g}, ${b}, 0.75), inset 0 0 12px rgba(${r}, ${g}, ${b}, 0.45)`;
      } else {
        el.style.background = "#20242f";
        el.style.boxShadow = "none";
      }
    }
  }

  function frameLoop(now) {
    const dt = Math.min(0.05, Math.max(0.001, (now - lastTime) / 1000));
    lastTime = now;

    if (wasm) {
      wasm.mq_tick(dt);
      const rgbaPtr = wasm.mq_render_rgba();
      imgData.data.set(new Uint8ClampedArray(wasm.memory.buffer, rgbaPtr, LCD_W * LCD_H * 4));
      ctx.putImageData(imgData, 0, 0);
      updatePadLedVisuals();
      if (wasm.mq_consume_save_dirty && wasm.mq_consume_save_dirty()) {
        const len = wasm.mq_export_save();
        if (len > 0) localStorage.setItem(SAVE_KEY, readIoString(len));
        refreshPadLabels();
      }
    }
    requestAnimationFrame(frameLoop);
  }

  function bindControls() {
    audioBtn.addEventListener("click", ensureAudio);
    const layoutBtn = document.getElementById("btn-layout");
    if (layoutBtn) {
      layoutBtn.addEventListener("click", () => {
        ensureAudio();
        if (wasm && wasm.mq_toggle_layout) {
          wasm.mq_toggle_layout();
          refreshPadLabels();
        }
      });
    }

    document.querySelectorAll("[data-btn]").forEach((btnEl) => {
      const id = Number(btnEl.dataset.btn);
      btnEl.addEventListener("pointerdown", (e) => {
        e.preventDefault();
        ensureAudio();
        btnEl.classList.add("pressed");
        if (wasm) wasm.mq_button_event(id, 1);
      });
      const rel = () => {
        btnEl.classList.remove("pressed");
        if (wasm) wasm.mq_button_event(id, 0);
      };
      btnEl.addEventListener("pointerup", rel);
      btnEl.addEventListener("pointerleave", rel);
    });

    document.getElementById("enc-left").addEventListener("click", () => {
      ensureAudio();
      if (wasm) wasm.mq_encoder_event(-1);
    });
    document.getElementById("enc-right").addEventListener("click", () => {
      ensureAudio();
      if (wasm) wasm.mq_encoder_event(1);
    });

    const knobs = [
      { id: "knob-vol", lbl: "val-vol", idx: 0 },
      { id: "knob-k1", lbl: "val-k1", idx: 1 },
      { id: "knob-k2", lbl: "val-k2", idx: 2 },
      { id: "knob-k3", lbl: "val-k3", idx: 3 },
    ];
    knobs.forEach((k) => {
      const el = document.getElementById(k.id);
      const valEl = document.getElementById(k.lbl);
      el.addEventListener("input", () => {
        const v = Number(el.value);
        valEl.textContent = `${Math.round((v / 127) * 100)}%`;
        if (wasm) wasm.mq_knob_event(k.idx, v);
      });
    });

    document.getElementById("cart-file").addEventListener("change", async (e) => {
      const file = e.target.files && e.target.files[0];
      if (!file || !wasm) return;
      ensureAudio();
      const text = await file.text();
      const len = copyBytesToWasm(new TextEncoder().encode(text));
      if (wasm.mq_load_cartridge(len)) {
        wasm.mq_finalize_kit();
        setStatus(`Loaded custom cartridge: ${file.name}`);
      } else {
        setStatus(`Invalid cartridge.json: ${file.name}`);
      }
    });

    document.getElementById("btn-reset-save").addEventListener("click", () => {
      localStorage.removeItem(SAVE_KEY);
      if (wasm) {
        const empty = new TextEncoder().encode("{}");
        wasm.mq_load_save(copyBytesToWasm(empty));
      }
      setStatus("Save data cleared.");
    });

    window.addEventListener("keydown", (e) => {
      if (e.repeat || !wasm) return;
      const k = e.key.toLowerCase();
      if (k in KEY_TO_PAD) {
        e.preventDefault();
        ensureAudio();
        const pad = KEY_TO_PAD[k];
        if (padEls[pad]) padEls[pad].classList.add("pressed");
        wasm.mq_pad_event(pad, 118, 1);
      } else if (k === "j") { ensureAudio(); wasm.mq_button_event(0, 1); }
      else if (k === "k") { ensureAudio(); wasm.mq_button_event(1, 1); }
      else if (k === "l") { ensureAudio(); wasm.mq_button_event(2, 1); }
      else if (k === " ") { e.preventDefault(); ensureAudio(); wasm.mq_button_event(3, 1); }
      else if (k === "escape") { wasm.mq_button_event(4, 1); }
      else if (k === "[") { wasm.mq_encoder_event(-1); }
      else if (k === "]") { wasm.mq_encoder_event(1); }
      else if (k === "-") { wasm.mq_button_event(6, 1); }
      else if (k === "=") { wasm.mq_button_event(7, 1); }
    });

    window.addEventListener("keyup", (e) => {
      if (!wasm) return;
      const k = e.key.toLowerCase();
      if (k in KEY_TO_PAD) {
        const pad = KEY_TO_PAD[k];
        if (padEls[pad]) padEls[pad].classList.remove("pressed");
        wasm.mq_pad_event(pad, 0, 0);
      }
    });
  }

  async function boot() {
    buildPadGrid();
    bindControls();
    try {
      const resp = await fetch("mpc_quest.wasm");
      if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
      const bytes = await resp.arrayBuffer();
      const { instance } = await WebAssembly.instantiate(bytes, {});
      wasm = instance.exports;
      wasm.mq_init();
      restoreSave();

      // Try starter cartridge relative to web/ (works from repo root or GitHub Pages)
      const ok = await loadCartridgeFromUrl("../cartridges/01-day-one-beats/cartridge.json") ||
                 await loadCartridgeFromUrl("cartridges/01-day-one-beats/cartridge.json");
      if (!ok) {
        setStatus("Running built-in Day One Beats cartridge (synth drums). Click Enable Audio or tap a pad!");
      }
      requestAnimationFrame(frameLoop);
    } catch (err) {
      setStatus(`Failed to load mpc_quest.wasm (${err.message}). Run python3 tools/build.py web first.`);
    }
  }

  boot();
})();
