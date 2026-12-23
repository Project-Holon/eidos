// The save open in the editor.  The backend holds it (src-tauri/src/
// save_edit.rs); this keeps the last answer, sends the changes one after
// another, and says whether something would be lost by leaving.
import { toast } from "morphe/menu.svelte";
import {
  editChange,
  editClose,
  editOpen,
  editSave,
  forgetEditArt,
  message,
  type EditChange,
  type EditLists,
  type EditView,
} from "./backend";

export const editor = $state({
  /** The profile and the slot of the open save. */
  profile: "",
  slot: 0,
  view: null as EditView | null,
  /** A field holds text that is not sent yet. */
  typing: false,
  /** Changes sent and not answered yet. */
  sent: 0,
  /** Counts the answers: a detail read apart from the view is read again. */
  rev: 0,
  busy: false,
  /** What the "unsaved changes" question waits to do. */
  leaving: null as (() => void) | null,
});
let named: EditLists | null = null;
/** The names to choose from; set while a save is open. */
export const lists = () => named!;

// Changes run in order, so a Save pressed right after a field was changed
// writes that change too.
let queue: Promise<unknown> = Promise.resolve();
let refused = 0;
function next<T>(run: () => Promise<T>): Promise<T> {
  const p = queue.then(run);
  queue = p.catch(() => {});
  return p;
}

export async function openEditor(profile: string, slot: number) {
  const r = await next(() => editOpen(profile, slot));
  forgetEditArt();
  named = r.lists;
  Object.assign(editor, { profile, slot, view: r.view, typing: false, leaving: null, busy: false });
}

/** Sends one change; false when it was refused (a note says why). */
export async function change(c: EditChange): Promise<boolean> {
  editor.typing = false;
  editor.sent++;
  try {
    editor.view = await next(() => editChange(c));
    editor.rev++;
    return true;
  } catch (e) {
    refused++;
    toast(message(e), true);
    return false;
  } finally {
    editor.sent--;
  }
}

/** Writes the save; false when that failed (nothing was written then). */
export async function save(): Promise<boolean> {
  editor.busy = true;
  try {
    // a field still being typed in sends its change first; when that is
    // refused, nothing is written and the player sees why
    const before = refused;
    (document.activeElement as HTMLElement | null)?.blur();
    await queue;
    if (refused !== before) return false;
    editor.view = await next(editSave);
    editor.typing = false;
    return true;
  } catch (e) {
    toast(message(e), true);
    return false;
  } finally {
    editor.busy = false;
  }
}

export const unsaved = () => editor.view !== null && (editor.view.dirty || editor.typing || editor.sent > 0);

export function closeEditor() {
  if (editor.view === null) return;
  Object.assign(editor, { view: null, typing: false, leaving: null });
  void next(editClose).catch(() => {});
}

/** Closes the editor and does `go`; asks first when changes are not saved. */
export async function leaveEditor(go: () => void) {
  // the click that leaves also ends the field that was typed in: its change
  // counts
  if (editor.sent > 0) await queue;
  if (unsaved()) {
    editor.leaving = go;
    return;
  }
  closeEditor();
  go();
}
