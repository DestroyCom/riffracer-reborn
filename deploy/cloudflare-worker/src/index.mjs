// Riff Racer Reborn - HTTP to HTTPS bridge for Cloudflare.
//
// The game only speaks plain HTTP. With the Cloudflare free plan, an HTTP request from a
// visitor reaches the origin on port 80. This Worker forwards every request to the same URL
// over HTTPS, so the origin only needs port 443.
//
// Subrequests from a Worker to its own zone go to the origin and do not trigger the Worker
// again. On *.workers.dev the request would target the Worker itself: it is refused.

export default {
  async fetch(request) {
    const url = new URL(request.url);
    if (url.hostname.endsWith(".workers.dev")) {
      return new Response("Not available on workers.dev: add a route on the server domain.\n", { status: 404 });
    }
    url.protocol = "https:";
    url.port = "";
    const response = await fetch(new Request(url, request));
    // Marker header: shows that a response went through the Worker (useful to diagnose routes).
    const marked = new Response(response.body, response);
    marked.headers.set("x-riffracer-bridge", "1");
    return marked;
  },
};
