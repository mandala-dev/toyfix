# ToyFix tablet pairing prototype

The HTTPS relay exposes two MCP tools for an open Android project. `get_selection` reads the active object name. `rename_selection(expected, name)` uses the ordinary undoable editor operation and requires a matching, single selection. Saving stays in ToyFix.

## Run a private trial

1. Use a host that the tablet and MCP client can reach. Install the Node dependencies with `npm ci` in this directory.
2. Set `RELAY_ORIGIN` to the relay's HTTPS origin, `BIND_ADDRESS` to its listening address, and `TLS_CERT` and `TLS_KEY` to its PEM certificate and private key paths. Set `OAUTH_REDIRECT_URI` to the exact callback URI of your MCP client. Start the server with `npm start`.
3. Build the Android APK as usual with `TOYFIX_PAIRING_URL` set to the same origin. A local development certificate must cover the host address and can be trusted for this relay alone by setting `TOYFIX_PAIRING_CA` to the PEM certificate during the debug build. Use a publicly trusted certificate for a Play bundle. Builds without a relay URL omit the pairing menu.
4. In ToyFix, select a single object and tap **Project → Connect to ChatGPT**. Keep the scene visible during the trial, using split screen if the MCP client is on the tablet.
5. Connect an OAuth-capable Streamable HTTP MCP client to `/mcp`, using public client ID `toyfix` with PKCE S256 and scope `scene.edit`. Enter the code from ToyFix in the relay's authorization form. Read the selection and rename it using the returned name as `expected`. Verify the viewport label and Undo.
6. Tap **Project → Disconnect ChatGPT**. Further calls should require pairing again. Opening another document also ends the session. A pairing code lasts five minutes and works once. Session state is in memory and expires within an hour.

The Android connection is outbound. USB and developer options are only needed if the developer chooses ADB to install or instrument a test APK. The relay transports the selected name and requested rename, without transferring the project file. A timed-out rename should be checked with a fresh selection read before retrying.

## Public trial

The website can remain on GitHub Pages. A separate service can serve the relay under a subdomain such as `connect.toyfix.org`. Configure its exact ChatGPT OAuth callback, test with a reachable HTTPS endpoint, and submit the remote MCP integration for plugin review. Personal-account availability on Android needs an actual ChatGPT trial. This experiment supplies neither a published plugin nor production hosting.
