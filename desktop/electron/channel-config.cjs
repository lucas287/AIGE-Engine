function resolveChannelConfig(appName = "", requestedChannel = "") {
  const normalizedName = String(appName || "").trim().toLowerCase();
  const normalizedChannel = String(requestedChannel || "").trim().toLowerCase();
  const isBeta = normalizedChannel === "beta" || /(^|\s)beta($|\s)/.test(normalizedName);
  return Object.freeze({
    channel: isBeta ? "beta" : "stable",
    productName: isBeta ? "AIGE Beta" : "AIGE",
    userDataDirectory: isBeta ? "AIGE Beta" : "AIGE",
    orchestratorPort: isBeta ? 8766 : 8765,
    orchestratorBaseUrl: isBeta ? "http://127.0.0.1:8766" : "http://127.0.0.1:8765"
  });
}

module.exports = { resolveChannelConfig };
