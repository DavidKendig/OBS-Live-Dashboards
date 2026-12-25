// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
// Browsers slow down a page's timers while OBS shows another scene, but not a worker's.
onmessage = ({data}) => setTimeout(() => postMessage(0), data);
