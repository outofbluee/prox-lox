(() => {
  "use strict";

  window.ProxLoxConfig = Object.freeze({
    // Switch to "/api" when the frontend and API are served by the ESP32.
    apiBaseUrl: "http://localhost:3001/api"
  });
})();
