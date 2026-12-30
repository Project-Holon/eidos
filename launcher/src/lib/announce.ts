// What a screen reader hears that no control says by itself: a page that
// changed, how far a download is, what a press did.  One hidden live region
// for the whole launcher; nothing here is visible.
//
// The pages take `toast` from here: the notice on the screen is morphe's,
// and its text goes to the live region as well unless morphe's own notice
// is one already.

import { tick } from "svelte";
import { toast as show } from "morphe/menu.svelte";
import { message, openFolder, speechWanted } from "./backend";

let region: HTMLElement | null = null;
let queue: string[] = [];
let writing = false;

/** The region, inside the open dialog when there is one: everything outside
 * a modal dialog is hidden from a screen reader. */
function place(): HTMLElement {
  const dialogs = document.querySelectorAll<HTMLDialogElement>("dialog[open]");
  const home = dialogs.length > 0 ? dialogs[dialogs.length - 1] : document.body;
  if (!region) {
    region = document.createElement("div");
    region.className = "sr-only";
    region.setAttribute("role", "status");
    region.setAttribute("aria-live", "polite");
    region.setAttribute("aria-atomic", "true");
  }
  if (region.parentElement !== home) {
    region.textContent = "";
    home.append(region);
  }
  return region;
}

const wait = (ms: number) => new Promise((r) => setTimeout(r, ms));

async function write() {
  if (writing) return;
  writing = true;
  while (queue.length > 0) {
    const el = place();
    el.textContent = "";
    // a reader needs the region empty for a moment to hear the same words twice
    await wait(80);
    el.textContent = queue.shift() ?? "";
    await wait(400);
  }
  writing = false;
}

/** Says `text` after what is being said. */
export function announce(text: string) {
  if (!text) return;
  queue.push(text);
  write();
}

/** morphe's notice, heard as well as seen. */
export function toast(text: string, bad = false) {
  show(text, bad);
  tick().then(async () => {
    await wait(50);
    const live = document.querySelectorAll('[role="status"], [role="alert"], [aria-live]');
    for (const el of live) if (el !== region && el.textContent?.includes(text)) return;
    announce(text);
  });
}

/** Says a stage's text when it changes, a percentage in it only at each
 * quarter. */
export function stageAnnouncer(): (text: string) => void {
  let words = "";
  let quarter = 0;
  return (text) => {
    const now = text.replace(/[\d.]+\s*%?/g, "");
    const m = /(\d+)(?:\.\d+)?\s*%/.exec(text);
    const q = m ? Math.floor(Number(m[1]) / 25) : 0;
    if (text && (now !== words || q > quarter)) announce(text);
    words = now;
    quarter = q;
  };
}

// The names, states and announcements above cost nobody anything.  Moving
// the focus does: a ring shows, and the arrows go on from another place.  So
// it is only moved for who has the speech switch on or runs a screen reader.
let moves = false;
speechWanted().then((on) => (moves = on)).catch(() => {});
export const movesFocus = (on: boolean) => (moves = moves || on);

/** The focus goes to `to` when the control that had it is gone or greyed
 * out: a row removed, a button that became a badge. */
export async function keepFocus(to: HTMLElement | null | undefined) {
  if (!moves) return;
  await tick();
  const cur = document.activeElement as HTMLElement | null;
  const lost = !cur || cur === document.body || !cur.isConnected || (cur as HTMLButtonElement).disabled;
  if (!lost || !to || !to.isConnected) return;
  if (to.tabIndex < 0) to.tabIndex = -1;
  to.focus();
}

/** `use:focused`: the control takes the focus when it appears (a question or
 * a field that takes the place of the button that asked for it). */
export function focused(el: HTMLElement) {
  if (moves) el.focus();
}

/// Opens a folder in the file manager, or says why it did not open.
export const showFolder = (...where: Parameters<typeof openFolder>) =>
  openFolder(...where).catch((e) => toast(message(e), true));
