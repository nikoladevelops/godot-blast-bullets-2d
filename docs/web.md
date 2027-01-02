# On the web

Choose **Compatibility**. It is the only renderer for web exports. Add a **Web** export preset in Godot and turn on **Extension Support**. Leave **Thread Support** off for the simplest setup.

## Hosting

Without threads you can use a static host without special isolation headers. For a threaded build, configure your server to send both headers on the game page.

```http
Cross-Origin-Opener-Policy: same-origin
Cross-Origin-Embedder-Policy: require-corp
```

The extension adds 7.7 MB to the download before compression. We measured about 1.9 MB compressed. Enable compression for WebAssembly files on your server. Check the transferred size of the library in the browser's Network tab.

## Prepare the first shot

Spawners prepare their shots when they enter the level. If a script fires a shot directly, call `warm_up` on a factory in the scene tree while the level loads. Give the shader time to draw before the fight. See the [first-shot example](phones.md#prepare-the-first-shot).

## When to try threads

The factory tick took about the same time with and without threads in most scenes. For flocks of several thousand bullets, threads cut tick time by 15 to 30% in a separate test with software drawing. Try both exports with your largest flock.

In headless Chromium on a Radeon 780M, 62 of 63 scenes ran at about 60 FPS in both builds. The slowest one, `waves_send_500`, replaces 500 enemies in every frame. It ran at 45.8 FPS without threads and 50.7 FPS with threads.

Compare [without threads](../test_project/benchmarks/devices/web.md) and [with threads](../test_project/benchmarks/devices/web-threads.md). The browser limited the runs to about 60 FPS. We did not test Firefox or Safari.

We also checked interpolation and Y-sorting in Chromium. The pictures from the build without threads matched desktop Compatibility.
