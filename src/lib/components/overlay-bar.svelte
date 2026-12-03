<script lang="ts">
  import { onMount } from "svelte";
  import type { UnlistenFn } from "@tauri-apps/api/event";

  import ClipChip from "./clip-chip.svelte";
  import ClippieMark from "./clippie-mark.svelte";
  import { setOverlayHover } from "$lib/tauri/commands";
  import { onOverlayStateChanged } from "$lib/tauri/overlay-events";
  import type { ClipSummary } from "$types/clip";

  interface Props {
    clips: ClipSummary[];
  }

  let { clips }: Props = $props();

  // The Rust core owns the window size and answers hover reports with an
  // authoritative `overlay-state` event; this component only renders that.
  let hovering = $state(false);
  // Clicking the brand pill pins the bar open — useful to browse clips
  // without holding the pointer over the bar. Pinning is a frontend intent:
  // hover-collapse reports are suppressed while pinned so the window and
  // this view stay in sync.
  let pinned = $state(false);

  let expanded = $derived(hovering || pinned);

  function enterBar() {
    hovering = true;
    void setOverlayHover(true).catch((error) => {
      // Optimistic hover: expansion must never wait for the core. If the
      // resize failed (e.g. a hyprctl deadline) the core emits no state
      // event, so drop the optimism here — otherwise expanded content keeps
      // rendering clipped inside the 10 px strip until the pointer leaves.
      hovering = false;
      console.error("failed to report hover-enter", error);
    });
  }

  function leaveBar() {
    hovering = false;
    if (!pinned) reportCollapsed();
  }

  function togglePin() {
    pinned = !pinned;
    if (pinned) {
      hovering = true;
      void setOverlayHover(true).catch((error) => {
        // The window never grew to the bar height: revert both the
        // optimistic hover and the pin instead of rendering expanded content
        // inside the strip.
        hovering = false;
        pinned = false;
        console.error("failed to report pin", error);
      });
    } else if (!hovering) {
      reportCollapsed();
    }
  }

  function reportCollapsed() {
    void setOverlayHover(false).catch((error) =>
      console.error("failed to report hover-leave", error),
    );
  }

  onMount(() => {
    // The core is authoritative: a reveal after a hide always resets to the
    // strip, even if the pointer never moved (no fresh enter/leave events).
    let unlisten: UnlistenFn | undefined;
    onOverlayStateChanged((stateExpanded) => {
      if (!stateExpanded) {
        hovering = false;
        pinned = false;
      }
    })
      .then((stop) => (unlisten = stop))
      .catch((error) => console.error("failed to subscribe to overlay state", error));

    return () => unlisten?.();
  });
</script>

<!-- The window is exactly the bar: a 420×10 strip by default, 420×56 while
     hovered/pinned. Size changes come from the Rust core, not from CSS. -->
<section
  class="dock"
  aria-label="Clippie clipboard bar"
  onpointerenter={enterBar}
  onpointerleave={leaveBar}
>
  <div class="bar" class:expanded>
    <button
      type="button"
      class="pill"
      onclick={togglePin}
      aria-expanded={expanded}
      title={pinned ? "Unpin the Clippie bar" : "Pin the Clippie bar open"}
    >
      <span class="mark"><ClippieMark /></span>
      <span class="name">Clippie</span>
      <span class="badge" title="{clips.length} clips in history">{clips.length}</span>
    </button>

    <div class="clips" aria-hidden={!expanded}>
      {#each clips as clip (clip.id)}
        <ClipChip {clip} />
      {/each}
    </div>

    <button type="button" class="settings" aria-label="Open Clippie settings" title="Settings">
      <svg
        width="18"
        height="18"
        viewBox="0 0 24 24"
        fill="none"
        stroke="currentColor"
        stroke-width="2"
        stroke-linecap="round"
        stroke-linejoin="round"
        aria-hidden="true"
      >
        <path
          d="M12.22 2h-.44a2 2 0 0 0-2 2v.18a2 2 0 0 1-1 1.73l-.43.25a2 2 0 0 1-2 0l-.15-.08a2 2 0 0 0-2.73.73l-.22.38a2 2 0 0 0 .73 2.73l.15.1a2 2 0 0 1 1 1.72v.51a2 2 0 0 1-1 1.74l-.15.09a2 2 0 0 0-.73 2.73l.22.38a2 2 0 0 0 2.73.73l.15-.08a2 2 0 0 1 2 0l.43.25a2 2 0 0 1 1 1.73V20a2 2 0 0 0 2 2h.44a2 2 0 0 0 2-2v-.18a2 2 0 0 1 1-1.73l.43-.25a2 2 0 0 1 2 0l.15.08a2 2 0 0 0 2.73-.73l.22-.39a2 2 0 0 0-.73-2.73l-.15-.08a2 2 0 0 1-1-1.74v-.5a2 2 0 0 1 1-1.74l.15-.09a2 2 0 0 0 .73-2.73l-.22-.38a2 2 0 0 0-2.73-.73l-.15.08a2 2 0 0 1-2 0l-.43-.25a2 2 0 0 1-1-1.73V4a2 2 0 0 0-2-2z"
        />
        <circle cx="12" cy="12" r="3" />
      </svg>
    </button>

    <!-- The only thing visible in the collapsed strip: a small affordance
         inviting hover. -->
    <span class="notch" aria-hidden="true"></span>
  </div>
</section>

<style>
  /* Fills the window the Rust core sized for the current state. */
  .dock {
    width: 100%;
    height: 100%;
  }

  .bar {
    position: relative;
    display: flex;
    align-items: center;
    gap: 8px;
    width: 100%;
    height: 100%;
    padding: 0 14px;
    overflow: hidden;
    background: var(--color-surface);
    border-bottom: 1px solid var(--color-hairline);
    border-radius: 0 0 6px 6px;
    transition:
      background-color var(--bar-expand-duration) var(--ease-expand),
      border-radius var(--bar-expand-duration) var(--ease-expand),
      border-color var(--bar-expand-duration) var(--ease-expand);
  }

  /* Expanded: the full glass bar, docked flush to the top edge. */
  .bar.expanded {
    background: var(--color-surface-raised);
    border-radius: 0 0 var(--radius-bar) var(--radius-bar);
    backdrop-filter: blur(12px);
  }

  .notch {
    position: absolute;
    top: 3px;
    left: 50%;
    width: 32px;
    height: 4px;
    border-radius: 9999px;
    background: var(--color-accent);
    opacity: 1;
    transform: translateX(-50%);
    transition: opacity var(--bar-expand-duration) var(--ease-expand);
  }

  .bar.expanded .notch {
    opacity: 0;
  }

  /* Content that only exists in the expanded state; fades out before it is
     hidden so collapse never clips mid-fade. */
  .pill,
  .clips,
  .settings {
    opacity: 0;
    visibility: hidden;
    transition:
      opacity var(--bar-expand-duration) var(--ease-expand),
      visibility 0s linear var(--bar-expand-duration);
  }

  .bar.expanded .pill,
  .bar.expanded .clips,
  .bar.expanded .settings {
    opacity: 1;
    visibility: visible;
    transition-delay: 60ms, 60ms;
  }

  .pill {
    display: inline-flex;
    flex-shrink: 0;
    align-items: center;
    gap: 8px;
    padding: 4px;
    color: var(--color-ink);
    font-size: 13px;
    font-weight: 600;
    letter-spacing: 0.01em;
    background: none;
    border: none;
    border-radius: 9999px;
    cursor: pointer;
    transition: color var(--bar-expand-duration) var(--ease-expand);
  }

  .mark {
    display: inline-flex;
    color: var(--color-accent);
  }

  .badge {
    display: inline-flex;
    align-items: center;
    justify-content: center;
    min-width: 18px;
    height: 18px;
    padding: 0 5px;
    font-size: 11px;
    font-weight: 700;
    line-height: 1;
    color: var(--color-accent-ink);
    background: var(--color-accent);
    border-radius: 9999px;
  }

  .clips {
    display: flex;
    flex: 1;
    gap: 8px;
    min-width: 0;
    overflow: hidden;
  }

  .settings {
    display: inline-flex;
    flex-shrink: 0;
    align-items: center;
    justify-content: center;
    width: 32px;
    height: 32px;
    color: var(--color-ink-muted);
    background: none;
    border: none;
    border-radius: 8px;
    cursor: pointer;
    transition: color 150ms ease-out, background-color 150ms ease-out;
  }

  .settings:hover {
    color: var(--color-ink);
    background: var(--color-chip);
  }

  /* Visible keyboard focus on every interactive element. */
  .pill:focus-visible,
  .settings:focus-visible {
    outline: 2px solid var(--color-accent);
    outline-offset: 2px;
  }

  @media (prefers-reduced-motion: reduce) {
    .bar,
    .notch,
    .pill,
    .clips,
    .settings {
      transition: none;
    }
  }
</style>
