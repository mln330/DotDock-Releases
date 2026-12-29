# Owner-gated native voice mode: isolated candidate

This is actual LVGL C++/WASM display source, isolated from the earlier rehearsal. It is not a relay or a deployment. No real account, token, microphone, external speech provider, or network participated in tests. Production physical PTT remains disabled by compilation guards; no firmware link or flash.

Use the exact JS/WASM pair from SHA256SUMS and the matching native-ptt.mjs. Rehearsal defaults to mode 'rehearsal' and requires an explicitly injected mock transport. Owner-only authenticated live route opts into 'owner-live' after server-side auth. This flag is presentation, not authorization, never use it as proof of account ownership. No fabricated usage in live Home. Native Test badge identifies owner-live emulation; Demo remains rehearsal.

```js
const ptt = setupNativePtt({
  call, mode:'owner-live', scopeExpiresMs: serverAuthorizedSessionExpiryEpochMs,
  allowProviderRecognition: () => /* explicit disclosed opt-in (audio may be processed by browser provider) */ false,
  submitTranscript: async (text, {signal, generation, source, renderView, deadlineMs}) => {
    // Relay integration independently authenticates, server binds request ID,
    // checks matching response + expiry; use signal for cancellation.
    // After receiving a validated immutable response, render exact bounded ViewSpec:
    // if (!renderView(rawViewJsonString, expiryEpochMilliseconds)) return false;
    // ACK matching response ONLY after renderView returned true.
    // return true only after ACK success. No mock success in owner-live.
    return false;
  }
});
```

Native generation-bound export dd_render_ptt_view validates and renders in one call, setting actual native Page::Generated and limiting local frame lifetime to remaining server TTL (max 180s). Browser callback rejects wrong generation, stale/cancelled operation, expired timestamp and second render. A Boolean success without valid render is rejected. Return true after successful ACK so generation is cleared without replacing the displayed frame. User navigation, interruption, new request, expiration clear view. Native frame clears at simulated monotonic TTL, JS timer uses wall-clock epoch and page lifecycle clearing. Server still owns real timeout, auth, TTL, cancellation, and ACK. Do not use old direct dd_render_view as an ACK gate.

Native Ask/Stop/Waiting for Dot has no separate review or exact phrase. Live mode requires numeric server-authorized scope expiry, caps transport deadline to min(scope, now+120s), rejects over-500-byte text, Unicode controls/format/unpaired surrogates during capture, requires recognition onstart, and issues exactly one injected transport per native generation. Actual browser device/provider recognition and live Dot response are untested.

Tests: bash build.sh; node test-native-ptt.mjs (rehearsal regression, hardened lifecycle); node test-live-ptt.mjs (fake transport and real native renderer including stale/invalid/expired/duplicate, ACK-gated completion, no Boolean-only success, cancellation before & after render, TTL); node ../dotdock-source/dotdock/wasm/test-renderer.mjs dist/dotdock-renderer.mjs regression (16 original frames). live-*.png are actual framebuffer captures only; CFP data is a historical fixture, not a live response. No deployment.

Scoped touch test: node test-scaled-live-touch.mjs extracts exact local relay v4 pointer handlers and runs them against actual LVGL WASM at 258×387 and 320×480 translated canvas rectangles with immediate pointerup. Framebuffer and state assertions cover all navigation buttons, local cost/timer, Ask/Stop/Cancel and capture cancellation on tab navigation. Live wrapper must also pass scopeExpiresMs:end; actual Android pointer behavior and hosted integration remain unverified.
