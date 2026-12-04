# Frontend design reference

Phase 3 takes its visual direction from the user-supplied
[dashboard-type-2 repository](https://github.com/rmnthn07/dashboard-type-2). Its
README describes a Next.js App Router and Tailwind dashboard with a warm, glassy
workspace aesthetic.

## Patterns to carry forward

- A warm charcoal-to-terracotta room backdrop with layered light gradients.
- Frosted translucent panels, soft inset highlights, subtle shadows, and large
  rounded corners for the application shell and cards.
- A compact icon rail that can expand into a labeled sidebar, with a clear active
  navigation state.
- A restrained coral accent for priority cards and alerts, balanced with quiet
  neutral sensor cards and legible dark text.
- Inter for interface text and Instrument Serif as an optional display accent.
- Small, purposeful motion for panel entry, value updates, and navigation.

## Adaptations required for Smart Room Guardian

- Keep the MVP's Simulation / Hardware selector visible in the dashboard header
  at the top-right; do not hide it in navigation.
- Give the active device identity, online/offline/stale state, and last-seen time
  stronger visual priority than generic dashboard counts.
- Replace the reference's business metrics with the four sensor cards, room
  status, automation mode, device controls, alerts, and sensor history.
- Use warm coral only for active alerts or high-priority actions; connection and
  sensor states also need readable text labels and accessible color contrast.
- Preserve the large-screen glass workspace, then adapt the sidebar and cards
  for mobile instead of copying the reference's fixed desktop viewport behavior.
- Reduce or remove decorative transitions when the user requests reduced motion;
  live sensor values must remain stable and easy to read while updating.

The dashboard in frontend/ adapts these visual patterns for the room monitoring
workflow. It does not import the reference repository's application code or
dependencies.
