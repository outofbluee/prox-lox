(() => {
  "use strict";

  async function request(endpoint) {
    const apiBaseUrl = window.ProxLoxConfig?.apiBaseUrl;
    if (typeof apiBaseUrl !== "string" || apiBaseUrl.trim() === "") {
      throw new Error("O endereço-base da API Prox-Lox não está configurado.");
    }

    const url = `${apiBaseUrl.replace(/\/+$/, "")}${endpoint}`;
    let response;

    try {
      response = await fetch(url, {
        headers: {
          Accept: "application/json"
        }
      });
    } catch {
      throw new Error(
        "Não foi possível conectar à API Prox-Lox. Verifique a conexão e o endereço configurado."
      );
    }

    let envelope;
    try {
      envelope = await response.json();
    } catch {
      const message = response.ok
        ? "A API Prox-Lox retornou uma resposta JSON inválida."
        : `A API Prox-Lox retornou HTTP ${response.status} com uma resposta inválida.`;
      throw new Error(message);
    }

    if (!response.ok) {
      const apiMessage = envelope?.error?.message;
      const message = typeof apiMessage === "string"
        ? `Erro HTTP ${response.status}: ${apiMessage}`
        : `A API Prox-Lox retornou HTTP ${response.status}.`;
      const error = new Error(message);
      error.status = response.status;
      error.code = envelope?.error?.code;
      throw error;
    }

    if (envelope === null ||
        typeof envelope !== "object" ||
        Array.isArray(envelope) ||
        typeof envelope.success !== "boolean") {
      throw new Error("A API Prox-Lox retornou um envelope de resposta inválido.");
    }

    if (!envelope.success) {
      const apiMessage = envelope.error?.message;
      const apiCode = envelope.error?.code;
      if (typeof apiMessage === "string" && typeof apiCode === "string") {
        throw new Error(`${apiMessage} (${apiCode})`);
      }
      if (typeof apiMessage === "string") {
        throw new Error(apiMessage);
      }
      throw new Error("A API Prox-Lox informou uma falha sem detalhes.");
    }

    if (!Object.prototype.hasOwnProperty.call(envelope, "data")) {
      throw new Error("A API Prox-Lox retornou um envelope sem o campo data.");
    }

    return envelope.data;
  }

  window.ProxLoxApi = Object.freeze({
    getDeviceStatus: () => request("/device/status"),
    getUsers: () => request("/users"),
    getGroups: () => request("/groups"),
    getChronoPies: () => request("/chrono-pies"),
    getPreferences: () => request("/preferences"),
    getLogs: () => request("/logs")
  });
})();
