// Runs before YouTube's TV page and answers the questions the page asks a TV about itself.
// isTypeSupported, h5vcc and enable_direct_sign_in are adapted from VacuumTube, Copyright (c) 2025-2026 shy, MIT License (see THIRD_PARTY_NOTICES.md).
(() => {
    if (location.hostname !== 'www.youtube.com' || !location.pathname.startsWith('/tv')) return
    const exit = () => chrome.webview.postMessage('exit')
    window.close = exit
    window.h5vcc = { system: { getVideoContainerSizeOverride: () => '3840x2160', userOnExitStrategy: 0, exit } }

    // The page runs its own scripts with eval; Chromium blocks that with Trusted Types, TVs do not.
    try { trustedTypes.createPolicy('default', { createHTML: s => s, createScript: s => s, createScriptURL: s => s }) } catch (e) { console.warn(e) }

    // "Sign in with your remote" needs TV hardware; without it the page offers the sign-in code.
    let environment
    Object.defineProperty(window, 'environment', {
        configurable: true,
        get: () => environment,
        set: value => { if (value) (value.flags ??= {}).enable_direct_sign_in = false; environment = value }
    })

    // TVs also check conditions such as width and frame rate. Chromium says yes to all of them and the page then assumes a 720p30 device.
    const hdr = matchMedia('(dynamic-range: high)').matches
    const upTo = limit => value => Number(value) > 0 && Number(value) <= limit
    const checks = {
        width: upTo(3840), height: upTo(2160), framerate: upTo(120), bitrate: upTo(200000000), channels: upTo(8),
        eotf: value => value === 'bt709' || (hdr && (value === 'smpte2084' || value === 'arib-std-b67')),
        cryptoblockformat: value => value === 'subsample', 'decode-to-texture': value => value === 'true' || value === 'false'
    }
    const hdrCodec = codec => {
        const parts = codec.trim().split('.')
        return ['16', '18'].includes(parts[0] === 'vp09' ? parts[6] : parts[0] === 'av01' ? parts[7] : '')
    }
    const supported = MediaSource.isTypeSupported.bind(MediaSource)
    MediaSource.isTypeSupported = type => {
        const kept = []
        for (const part of String(type).split(';')) {
            const at = part.indexOf('='), key = part.slice(0, at).trim().toLowerCase(), value = part.slice(at + 1).trim().replace(/^"|"$/g, '')
            if (at > 0 && Object.hasOwn(checks, key)) {
                if (!checks[key](value)) return false
            } else {
                if (key === 'codecs' && !hdr && value.split(',').some(hdrCodec)) return false
                kept.push(part)
            }
        }
        return supported(kept.join(';'))
    }
})()
