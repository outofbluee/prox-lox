
const pageContent = document.querySelector("#page-content");
const navigation = document.querySelector("#main-nav");
const GROUP_PERMISSIONS = Object.freeze([
  { id: "open", label: "Abrir" },
  { id: "lock", label: "Trancar" },
  { id: "configure", label: "Configurar" },
  { id: "register", label: "Cadastrar" }
]);
const PERMISSION_OVERRIDE_OPTIONS = Object.freeze([
  { value: "inherit", label: "Herdar do grupo" },
  { value: "grant", label: "Conceder individualmente" },
  { value: "deny", label: "Remover individualmente" }
]);
const PERMISSION_OVERRIDE_VALUES = Object.freeze(
  PERMISSION_OVERRIDE_OPTIONS.map(option => option.value)
);
const CREDENTIAL_TYPES = Object.freeze(["RFID", "NFT"]);

function createInheritedPermissionOverrides() {
  return Object.fromEntries(GROUP_PERMISSIONS.map(permission => [permission.id, "inherit"]));
}

function calculateEffectivePermissions(user, group) {
  const effectivePermissions = new Set(group.permissions);

  GROUP_PERMISSIONS.forEach(permission => {
    const override = user.permissionOverrides?.[permission.id] ?? "inherit";

    if (override === "grant") {
      effectivePermissions.add(permission.id);
    } else if (override === "deny") {
      effectivePermissions.delete(permission.id);
    }
  });

  if (!effectivePermissions.has("configure")) {
    effectivePermissions.delete("register");
  }

  return GROUP_PERMISSIONS
    .filter(permission => effectivePermissions.has(permission.id))
    .map(permission => permission.id);
}

// Dados fictícios mantidos em memória durante a execução.
const groups = [
  {
    id: "group-admin",
    name: "Administradores",
    permissions: ["open", "lock", "configure", "register"],
    chronoAllow: { enabled: false, start: "", end: "" }
  },
  {
    id: "group-gaming",
    name: "Gaming",
    permissions: ["open"],
    chronoAllow: { enabled: true, start: "09:00", end: "14:00" }
  }
];
let nextGroupId = groups.length + 1;

const users = [
  {
    id: "user-1",
    name: "João Silva",
    groupId: "group-admin",
    credential: { type: "NFT", identifier: "NFT-001" },
    permissionOverrides: createInheritedPermissionOverrides(),
    active: true
  },
  {
    id: "user-2",
    name: "Maria Oliveira",
    groupId: "group-gaming",
    credential: { type: "NFT", identifier: "NFT-002" },
    permissionOverrides: createInheritedPermissionOverrides(),
    active: true
  },
  {
    id: "user-3",
    name: "Pedro Santos",
    groupId: "group-gaming",
    credential: { type: "NFT", identifier: "NFT-003" },
    permissionOverrides: createInheritedPermissionOverrides(),
    active: true
  }
];
let nextUserId = users.length + 1;
let editingUserId = null;
let editingGroupId = null;
let dashboardDataPromise = null;
let usersDataPromise = null;
let groupsDataPromise = null;
let chronoPiesDataPromise = null;
let logsDataPromise = null;
let preferencesDataPromise = null;
let groupsPageData = {
  groups: [],
  chronoPies: [],
  chronoPiesStatus: "idle"
};
let expandedGroupIds = new Set();
let groupsPageRequestId = 0;
let groupsChronoRequestId = 0;
let usersPageData = {
  users: [],
  groups: [],
  chronoPies: [],
  groupsError: null,
  chronoPiesError: null
};
let expandedUserIds = new Set();
let usersPageRequestId = 0;
let historyPageData = {
  logs: [],
  usersById: new Map(),
  logsStatus: "idle",
  usersStatus: "idle"
};
let historyPageRequestId = 0;
let preferencesPageRequestId = 0;

const userStatusLabels = new Map([
  ["active", "Ativo"],
  ["suspended", "Suspenso"]
]);
const credentialStatusLabels = new Map([
  ["active", "Ativa"],
  ["revoked", "Revogada"]
]);
const roleLabels = new Map([
  ["member", "Membro"],
  ["manager", "Gerente"]
]);
const credentialTypeLabels = new Map([
  ["rfid", "RFID"],
  ["nft", "NFT"]
]);
const weekdayLabels = new Map([
  ["monday", "segunda-feira"],
  ["tuesday", "terça-feira"],
  ["wednesday", "quarta-feira"],
  ["thursday", "quinta-feira"],
  ["friday", "sexta-feira"],
  ["saturday", "sábado"],
  ["sunday", "domingo"]
]);
const logEventLabels = new Map([
  ["door_open", "Porta aberta"],
  ["door_lock", "Porta trancada"],
  ["config_access", "Acesso à configuração"],
  ["api_action", "Ação pela API"],
  ["AUTH_GRANTED", "Autorização concedida"],
  ["AUTH_DENIED", "Autorização recusada"],
  ["LOGS_ACCESSED", "Consulta ao histórico"]
]);
const logsUnavailableMessage = "O histórico estará disponível após a integração da autenticação administrativa.";
const preferenceModeLabels = new Map([
  ["peace_mode", "Livre acesso"],
  ["lock_mode", "Modo de bloqueio"],
  ["custom", "Personalizado"]
]);

function appendAccessCell(row, value) {
  const cell = document.createElement("td");
  cell.textContent = value;
  row.append(cell);
  return cell;
}

// Tela Dashboard
function setDashboardIndicator(selector, text, state, errorMessage = "") {
  const indicator = pageContent.querySelector(selector);

  if (!indicator) {
    return;
  }

  indicator.textContent = text;
  indicator.dataset.state = state;
  indicator.setAttribute("aria-busy", String(state === "loading"));
  indicator.classList.remove("text-success", "text-danger", "text-secondary", "text-warning");

  if (state === "loading") {
    indicator.classList.add("text-secondary");
  } else if (state === "error") {
    indicator.classList.add("text-danger");
    indicator.title = errorMessage;
  } else if (selector === '[data-dashboard-indicator="device"]') {
    const statusClass = state === "online"
      ? "text-success"
      : state === "offline"
        ? "text-danger"
        : "text-warning";
    indicator.classList.add(statusClass);
    indicator.removeAttribute("title");
  } else {
    indicator.removeAttribute("title");
  }
}

function hasValidUserCredentials(credentials) {
  return credentials === null || (Array.isArray(credentials) && credentials.every(credential =>
    credential &&
    typeof credential.id === "string" &&
    typeof credential.type === "string" &&
    typeof credential.identifier === "string" &&
    typeof credential.status === "string" &&
    (credential.expires_at === null || typeof credential.expires_at === "string") &&
    Object.prototype.hasOwnProperty.call(credential, "expires_at")
  ));
}

function getUsersData() {
  if (!usersDataPromise) {
    usersDataPromise = Promise.resolve()
      .then(() => window.ProxLoxApi.getUsers())
      .then(data => {
        if (!Array.isArray(data?.users) || data.users.some(user =>
          !user ||
          typeof user.id !== "string" ||
          typeof user.name !== "string" ||
          typeof user.status !== "string" ||
          !Array.isArray(user.groups) ||
          !user.groups.every(group =>
            group &&
            typeof group.group_id === "string" &&
            typeof group.role === "string" &&
            group.permission_overrides !== null &&
            typeof group.permission_overrides === "object" &&
            !Array.isArray(group.permission_overrides) &&
            Array.isArray(group.permission_overrides.grant) &&
            group.permission_overrides.grant.every(permission => typeof permission === "string") &&
            Array.isArray(group.permission_overrides.deny) &&
            group.permission_overrides.deny.every(permission => typeof permission === "string") &&
            (group.chrono_pie === null || typeof group.chrono_pie === "string")
          ) ||
          !hasValidUserCredentials(user.credentials)
        )) {
          throw new Error("A API retornou uma lista de usuários inválida.");
        }

        return { success: true, data };
      })
      .catch(error => ({ success: false, error }));
  }

  return usersDataPromise;
}

function getLogsData() {
  if (!logsDataPromise) {
    logsDataPromise = Promise.resolve()
      .then(() => window.ProxLoxApi.getLogs())
      .then(data => {
        const hasOptionalString = (log, key) =>
          Object.prototype.hasOwnProperty.call(log, key) &&
          (log[key] === null || typeof log[key] === "string");

        if (!Array.isArray(data?.logs) || data.logs.some(log =>
          !log ||
          typeof log !== "object" ||
          Array.isArray(log) ||
          !hasOptionalString(log, "id") ||
          (log.id !== null && log.id.trim() === "") ||
          !hasOptionalString(log, "timestamp") ||
          typeof log.event !== "string" ||
          log.event.trim() === "" ||
          !hasOptionalString(log, "user_id") ||
          !hasOptionalString(log, "credential_type") ||
          !hasOptionalString(log, "source_ipv4") ||
          (log.source_ipv4 !== null && !isLogIpv4(log.source_ipv4))
        )) {
          throw new Error("A API retornou uma lista de registros inválida.");
        }

        return { success: true, data };
      })
      .catch(error => ({
        success: false,
        unavailable: error?.status === 503 && error.code === "LOGS_AUTHENTICATION_UNAVAILABLE",
        error
      }));
  }

  return logsDataPromise;
}

function isLogIpv4(address) {
  const parts = address.split(".");
  return parts.length === 4 && parts.every(part =>
    part.trim() === part && /^(?:0|[1-9]\d{0,2})$/.test(part) && Number(part) <= 255
  );
}

function getPreferencesData() {
  if (!preferencesDataPromise) {
    preferencesDataPromise = Promise.resolve()
      .then(() => window.ProxLoxApi.getPreferences())
      .then(data => {
        const preferences = data?.preferences;

        if (!preferences ||
            typeof preferences !== "object" ||
            Array.isArray(preferences) ||
            typeof preferences.s_web_connection !== "boolean" ||
            (preferences.network_ssid !== null &&
              typeof preferences.network_ssid !== "string") ||
            (preferences.network_password_configured !== null &&
              typeof preferences.network_password_configured !== "boolean") ||
            typeof preferences.current_mode !== "string") {
          throw new Error("A API retornou preferências inválidas.");
        }

        return {
          success: true,
          data: {
            preferences: {
              s_web_connection: preferences.s_web_connection,
              network_ssid: preferences.network_ssid,
              network_password_configured: preferences.network_password_configured,
              current_mode: preferences.current_mode
            }
          }
        };
      })
      .catch(error => ({ success: false, error }));
  }

  return preferencesDataPromise;
}

function getGroupsData() {
  if (!groupsDataPromise) {
    groupsDataPromise = Promise.resolve()
      .then(() => window.ProxLoxApi.getGroups())
      .then(data => {
        if (!Array.isArray(data?.groups) || data.groups.some(group =>
          !group ||
          typeof group.id !== "string" ||
          typeof group.name !== "string" ||
          !Number.isFinite(group.rank) ||
          !group.roles ||
          typeof group.roles !== "object" ||
          Array.isArray(group.roles) ||
          (group.chrono_pie !== null && typeof group.chrono_pie !== "string") ||
          Object.values(group.roles).some(role =>
            !role ||
            typeof role !== "object" ||
            Array.isArray(role) ||
            !Number.isFinite(role.rank) ||
            !Array.isArray(role.permissions) ||
            role.permissions.some(permission => typeof permission !== "string") ||
            (role.chrono_pie !== null && typeof role.chrono_pie !== "string")
          )
        )) {
          throw new Error("A API retornou uma lista de grupos inválida.");
        }

        return { success: true, data };
      })
      .catch(error => ({ success: false, error }));
  }

  return groupsDataPromise;
}

function getChronoPiesData() {
  if (!chronoPiesDataPromise) {
    chronoPiesDataPromise = Promise.resolve()
      .then(() => window.ProxLoxApi.getChronoPies())
      .then(data => {
        if (!Array.isArray(data?.chrono_pies) || data.chrono_pies.some(chronoPie =>
          !chronoPie ||
          typeof chronoPie.id !== "string" ||
          typeof chronoPie.timezone !== "string" ||
          !Array.isArray(chronoPie.periods) ||
          chronoPie.periods.some(period =>
            !period ||
            typeof period.id !== "string" ||
            !Array.isArray(period.days) ||
            period.days.some(day => typeof day !== "string") ||
            typeof period.start !== "string" ||
            typeof period.end !== "string" ||
            !Array.isArray(period.permissions) ||
            period.permissions.some(permission => typeof permission !== "string")
          )
        )) {
          throw new Error("A API retornou uma lista de Chrono-Pies inválida.");
        }

        return { success: true, data };
      })
      .catch(error => ({ success: false, error }));
  }

  return chronoPiesDataPromise;
}

function getDashboardData() {
  if (!dashboardDataPromise) {
    const getDeviceStatus = Promise.resolve()
      .then(() => window.ProxLoxApi.getDeviceStatus())
      .then(data => {
        if (typeof data?.status !== "string" || data.status.trim() === "") {
          throw new Error("A API retornou um status de dispositivo inválido.");
        }

        return { success: true, data };
      })
      .catch(error => ({ success: false, error }));
    const getUsers = getUsersData();

    dashboardDataPromise = Promise.all([getDeviceStatus, getUsers]);
  }

  return dashboardDataPromise;
}

function loadDashboardData() {
  getDashboardData().then(([deviceResult, usersResult]) => {
    if (deviceResult.success) {
      const status = deviceResult.data.status.trim();
      const normalizedStatus = status.toLocaleLowerCase();
      const label = normalizedStatus === "online"
        ? "Online"
        : status.charAt(0).toLocaleUpperCase() + status.slice(1);
      const state = normalizedStatus === "online"
        ? "online"
        : normalizedStatus === "offline"
          ? "offline"
          : "unknown";

      setDashboardIndicator('[data-dashboard-indicator="device"]', label, state);
    } else {
      const message = deviceResult.error instanceof Error
        ? deviceResult.error.message
        : "Não foi possível carregar o status do dispositivo.";
      setDashboardIndicator(
        '[data-dashboard-indicator="device"]',
        "Indisponível",
        "error",
        message
      );
    }

    if (usersResult.success) {
      setDashboardIndicator(
        '[data-dashboard-indicator="users"]',
        String(usersResult.data.users.length),
        "success"
      );
    } else {
      const message = usersResult.error instanceof Error
        ? usersResult.error.message
        : "Não foi possível carregar a quantidade de usuários.";
      setDashboardIndicator(
        '[data-dashboard-indicator="users"]',
        "Indisponível",
        "error",
        message
      );
    }
  });
}

async function loadDashboardLogs() {
  const selector = "[data-dashboard-logs]";
  const tableBody = pageContent.querySelector(selector);
  const result = await getLogsData();
  if (pageContent.querySelector(selector) !== tableBody) {
    return;
  }
  if (!result.success || result.data.logs.length === 0) {
    const row = document.createElement("tr");
    const message = result.unavailable ? logsUnavailableMessage
      : result.success ? "Nenhum registro encontrado."
      : "Não foi possível carregar os registros recentes.";
    const cell = appendAccessCell(row, message);
    cell.colSpan = 3;
    tableBody.replaceChildren(row);
    return;
  }

  const usersResult = await getUsersData();
  if (pageContent.querySelector(selector) !== tableBody) {
    return;
  }
  const usersById = usersResult.success
    ? new Map(usersResult.data.users.map(user => [user.id, user]))
    : new Map();
  const rows = getOrderedLogEntries(result.data.logs, usersById).slice(0, 5)
    .map(({ log, timestamp, actorLabel }) => {
      const row = document.createElement("tr");
      appendAccessCell(row, actorLabel);
      appendAccessCell(row, timestamp.display);
      appendAccessCell(row, getHistoryEventLabel(log.event));
      return row;
    });
  tableBody.replaceChildren(...rows);
}

function renderDashboard() {
  return `
    <div class="page-heading">
      <h2 class="page-title">Dashboard</h2>
      <div class="text-secondary">
        Visão geral da fechadura inteligente
      </div>
    </div>

    <div class="row row-deck row-cards">

      <div class="col-sm-6 col-xl-4">
        <div class="card">
          <div class="card-body">
            <div class="subheader">Estado da fechadura</div>
            <div class="h1 mb-0 text-secondary" data-dashboard-indicator="device" data-state="loading" aria-live="polite" aria-busy="true">Carregando...</div>
          </div>
        </div>
      </div>

      <div class="col-sm-6 col-xl-4">
        <div class="card">
          <div class="card-body">
            <div class="subheader">Usuários cadastrados</div>
            <div class="h1 mb-0 text-secondary" data-dashboard-indicator="users" data-state="loading" aria-live="polite" aria-busy="true">Carregando...</div>
          </div>
        </div>
      </div>

      <div class="col-12">
        <div class="card">
          <div class="card-header">
            <h3 class="card-title">Registros recentes</h3>
          </div>

          <div class="table-responsive">
            <table class="table table-vcenter card-table">
              <thead>
                <tr>
                  <th>Ator</th>
                  <th>Data e horário</th>
                  <th>Evento</th>
                </tr>
              </thead>
              <tbody data-dashboard-logs aria-live="polite">
                <tr><td colspan="3">Carregando registros...</td></tr>
              </tbody>
            </table>
          </div>
        </div>
      </div>

    </div>
  `;
}

// Tela de usuários
function renderUsers() {
  return `
    <div id="users-page">
      <div class="page-heading users-page-heading">
        <div>
          <h2 class="page-title">Usuários e chaves</h2>
          <p class="page-description">Consulte usuários, grupos, cargos e credenciais.</p>
        </div>
      </div>

      <section class="users-summary" aria-label="Resumo de usuários">
        <article class="summary-card">
          <span class="summary-card__label">Total de usuários</span>
          <strong class="summary-card__value" data-user-stat="total" aria-live="polite" aria-busy="true">Carregando...</strong>
        </article>
        <article class="summary-card">
          <span class="summary-card__label">Ativos</span>
          <strong class="summary-card__value" data-user-stat="active" aria-live="polite" aria-busy="true">Carregando...</strong>
        </article>
        <article class="summary-card">
          <span class="summary-card__label">Suspensos</span>
          <strong class="summary-card__value" data-user-stat="suspended" aria-live="polite" aria-busy="true">Carregando...</strong>
        </article>
      </section>

      <div class="users-feedback alert" role="status" aria-live="polite" hidden></div>

      <section class="filter-toolbar" aria-label="Pesquisa e filtros de usuários">
        <div>
          <label class="form-label" for="user-search">Pesquisar</label>
          <input
            class="form-control"
            id="user-search"
            type="search"
            placeholder="Nome ou identificador da credencial"
            data-user-filter
            disabled
          >
        </div>
        <div>
          <label class="form-label" for="user-status-filter">Situação</label>
          <select class="form-select" id="user-status-filter" data-user-filter disabled>
            <option value="">Todas</option>
            <option value="active">Ativos</option>
            <option value="suspended">Suspensos</option>
          </select>
        </div>
        <div>
          <label class="form-label" for="user-group-filter">Grupo</label>
          <select class="form-select" id="user-group-filter" data-user-filter disabled>
            <option value="">Carregando grupos...</option>
          </select>
        </div>
      </section>

      <div class="card users-list-card">
        <div class="card-header">
          <h3 class="card-title">Usuários cadastrados</h3>
          <span class="text-secondary" data-user-result-count></span>
        </div>

        <div class="table-responsive">
          <table class="table table-vcenter card-table users-table">
            <thead>
              <tr>
                <th>Usuário</th>
                <th>Situação</th>
                <th>Grupos e cargos</th>
                <th>Credenciais</th>
                <th><span class="visually-hidden">Detalhes</span></th>
              </tr>
            </thead>
            <tbody id="user-table-body" aria-live="polite" aria-busy="true"></tbody>
          </table>
        </div>
      </div>
    </div>
  `;
}

function populateUserGroupOptions() {
  const select = pageContent.querySelector("#user-group");

  groups.forEach(group => {
    const option = document.createElement("option");
    option.value = group.id;
    option.textContent = group.name;
    select.append(option);
  });
}

function renderUserRows() {
  const tableBody = pageContent.querySelector("#user-table-body");
  tableBody.replaceChildren();

  users.forEach(user => {
    const row = document.createElement("tr");
    const nameCell = document.createElement("td");
    const groupCell = document.createElement("td");
    const typeCell = document.createElement("td");
    const identifierCell = document.createElement("td");
    const statusCell = document.createElement("td");
    const actionCell = document.createElement("td");
    const status = document.createElement("span");
    const editButton = document.createElement("button");
    const removeButton = document.createElement("button");

    nameCell.textContent = user.name;
    const group = groups.find(item => item.id === user.groupId);
    groupCell.textContent = group ? group.name : "Grupo desconhecido";
    typeCell.textContent = user.credential.type;
    identifierCell.textContent = user.credential.identifier;
    status.className = `badge ${user.active ? "bg-success-lt" : "bg-secondary-lt"}`;
    status.textContent = user.active ? "Ativo" : "Inativo";
    editButton.className = "btn btn-outline-primary btn-sm me-2";
    editButton.type = "button";
    editButton.textContent = "Editar";
    editButton.dataset.action = "edit-user";
    editButton.dataset.userId = user.id;
    editButton.setAttribute("aria-label", `Editar usuário ${user.name}`);
    removeButton.className = "btn btn-outline-danger btn-sm";
    removeButton.type = "button";
    removeButton.textContent = "Remover";
    removeButton.dataset.action = "remove-user";
    removeButton.dataset.userId = user.id;
    removeButton.setAttribute("aria-label", `Remover usuário ${user.name}`);

    statusCell.append(status);
    actionCell.append(editButton, removeButton);
    row.append(nameCell, groupCell, typeCell, identifierCell, statusCell, actionCell);
    tableBody.append(row);
  });
}

function appendDetailField(container, label, value) {
  const field = document.createElement("div");
  field.className = "user-detail-field";

  const labelElement = document.createElement("dt");
  labelElement.textContent = label;
  const valueElement = document.createElement("dd");
  valueElement.textContent = value;

  field.append(labelElement, valueElement);
  container.append(field);
}

function appendDetailValues(container, label, values) {
  const field = document.createElement("div");
  field.className = "user-detail-field";
  const labelElement = document.createElement("dt");
  labelElement.textContent = label;
  const valuesElement = document.createElement("dd");

  if (!Array.isArray(values)) {
    valuesElement.textContent = "Indisponível";
  } else if (values.length === 0) {
    valuesElement.textContent = "Nenhuma";
  } else {
    const list = document.createElement("ul");
    list.className = "user-detail-values";
    values.forEach(value => {
      const item = document.createElement("li");
      item.textContent = value;
      list.append(item);
    });
    valuesElement.append(list);
  }

  field.append(labelElement, valuesElement);
  container.append(field);
}

function getUserStatusLabel(status) {
  return userStatusLabels.get(status) ?? status;
}

function getCredentialStatusLabel(status) {
  return credentialStatusLabels.get(status) ?? status;
}

function getRoleLabel(role) {
  return roleLabels.get(role) ?? role;
}

function getCredentialTypeLabel(type) {
  return credentialTypeLabels.get(type) ?? type;
}

function appendChronoReference(container, label, reference, chronoPies) {
  const referenceSection = document.createElement("section");
  referenceSection.className = "user-chrono-reference";
  const referenceHeading = document.createElement("h6");
  referenceHeading.textContent = label;
  referenceSection.append(referenceHeading);
  appendDetailField(
    referenceSection,
    "Referência",
    reference === null ? "null" : String(reference)
  );

  if (typeof reference !== "string") {
    container.append(referenceSection);
    return;
  }

  const chronoPie = chronoPies.find(item => item.id === reference);
  if (!chronoPie) {
    const note = document.createElement("p");
    note.className = "user-detail-note";
    note.textContent = usersPageData.chronoPiesError
      ? "As configurações Chrono-Pie não puderam ser carregadas."
      : reference === "default"
        ? "Referência especial; a configuração herdada não é resolvida nesta tela."
        : "Nenhuma configuração correspondente foi retornada pela API.";
    referenceSection.append(note);
    container.append(referenceSection);
    return;
  }

  appendDetailField(referenceSection, "Fuso horário", chronoPie.timezone);
  chronoPie.periods.forEach(period => {
    const periodSection = document.createElement("div");
    periodSection.className = "user-chrono-period";
    const periodHeading = document.createElement("h6");
    periodHeading.textContent = period.id;
    periodSection.append(periodHeading);
    appendDetailField(
      periodSection,
      "Dias",
      period.days.map(day => weekdayLabels.get(day) ?? day).join(", ")
    );
    const hours = document.createElement("div");
    hours.className = "user-chrono-hours";
    appendDetailField(hours, "Início", period.start);
    appendDetailField(hours, "Fim", period.end);
    periodSection.append(hours);
    appendDetailValues(periodSection, "Permissões", period.permissions);
    referenceSection.append(periodSection);
  });
  container.append(referenceSection);
}

function createUserDetails(user) {
  const panel = document.createElement("div");
  panel.className = "user-detail-panel";
  const identityColumn = document.createElement("div");
  identityColumn.className = "user-detail-column";
  const identity = document.createElement("section");
  identity.className = "user-detail-section";
  const identityHeading = document.createElement("h4");
  identityHeading.textContent = "Identificação";
  identity.append(identityHeading);
  appendDetailField(identity, "UUID", user.id);
  appendDetailField(identity, "Situação", getUserStatusLabel(user.status));
  identityColumn.append(identity);

  const credentialsSection = document.createElement("section");
  credentialsSection.className = "user-detail-section";
  const credentialsHeading = document.createElement("h4");
  credentialsHeading.textContent = "Credenciais";
  credentialsSection.append(credentialsHeading);

  if (user.credentials === null) {
    appendDetailField(credentialsSection, "Credenciais", "Indisponíveis nesta versão.");
  } else if (user.credentials.length === 0) {
    appendDetailField(credentialsSection, "Credenciais", "Nenhuma cadastrada.");
  }
  for (const credential of user.credentials ?? []) {
    const credentialSection = document.createElement("section");
    credentialSection.className = "user-association";
    const heading = document.createElement("h5");
    heading.textContent = getCredentialTypeLabel(credential.type);
    credentialSection.append(heading);
    appendDetailField(credentialSection, "Identificador", credential.identifier);
    appendDetailField(
      credentialSection,
      "Estado",
      getCredentialStatusLabel(credential.status)
    );
    appendDetailField(
      credentialSection,
      "Expiração",
      credential.expires_at === null ? "null" : credential.expires_at
    );
    credentialsSection.append(credentialSection);
  }
  identityColumn.append(credentialsSection);

  const groupsSection = document.createElement("section");
  groupsSection.className = "user-detail-section";
  const groupsHeading = document.createElement("h4");
  groupsHeading.textContent = "Grupos, cargos e permissões";
  groupsSection.append(groupsHeading);
  if (user.groups.length === 0) {
    appendDetailField(groupsSection, "Associações", "Nenhum grupo associado.");
  }

  const groupsById = new Map(usersPageData.groups.map(group => [group.id, group]));
  user.groups.forEach(association => {
    const group = groupsById.get(association.group_id);
    const associationSection = document.createElement("section");
    associationSection.className = "user-association";
    const heading = document.createElement("h5");
    heading.textContent = group
      ? group.name
      : usersPageData.groupsError
        ? "Nome do grupo indisponível"
        : "Grupo não encontrado";
    associationSection.append(heading);
    appendDetailField(associationSection, "ID do grupo", association.group_id);
    appendDetailField(associationSection, "Cargo", getRoleLabel(association.role));

    const overrides = association.permission_overrides;
    appendDetailValues(
      associationSection,
      "Permissões explicitamente concedidas",
      overrides?.grant
    );
    appendDetailValues(
      associationSection,
      "Permissões explicitamente removidas",
      overrides?.deny
    );
    appendChronoReference(
      associationSection,
      "Chrono-Pie da associação",
      association.chrono_pie,
      usersPageData.chronoPies
    );

    const role = group?.roles?.[association.role];
    if (role) {
      appendChronoReference(
        associationSection,
        "Chrono-Pie do cargo",
        role.chrono_pie,
        usersPageData.chronoPies
      );
    }
    if (group) {
      appendChronoReference(
        associationSection,
        "Chrono-Pie do grupo",
        group.chrono_pie,
        usersPageData.chronoPies
      );
    }

    groupsSection.append(associationSection);
  });
  panel.append(identityColumn, groupsSection);

  return panel;
}

function getUserGroupSummary(user) {
  if (user.groups.length === 0) {
    return "Sem grupos";
  }

  const groupsById = new Map(usersPageData.groups.map(group => [group.id, group]));
  const summary = document.createElement("div");
  summary.className = "user-group-summary";
  user.groups.forEach(association => {
    const group = groupsById.get(association.group_id);
    const badge = document.createElement("span");
    badge.className = "badge bg-secondary-lt";
    const groupName = group
      ? group.name
      : usersPageData.groupsError
        ? "Grupo indisponível"
        : "Grupo não encontrado";
    badge.textContent = `${groupName} · ${getRoleLabel(association.role)}`;
    summary.append(badge);
  });
  return summary;
}

function getUserCredentialSummary(user) {
  if (user.credentials === null) {
    return "Credenciais indisponíveis";
  }
  if (user.credentials.length === 0) {
    return "Sem credenciais";
  }

  const types = [...new Set(user.credentials.map(credential => credential.type))];
  const translatedTypes = types.map(getCredentialTypeLabel);
  return `${user.credentials.length} ${user.credentials.length === 1 ? "credencial" : "credenciais"} · ${translatedTypes.join(", ")}`;
}

function renderUserListState(message, { isError = false, isLoading = false, canRetry = false } = {}) {
  const tableBody = pageContent.querySelector("#user-table-body");
  tableBody.replaceChildren();
  tableBody.setAttribute("aria-busy", String(isLoading));

  const row = document.createElement("tr");
  const cell = document.createElement("td");
  cell.colSpan = 5;
  cell.className = `text-center py-4 ${isError ? "text-danger" : "text-secondary"}`;
  cell.setAttribute("role", "status");
  cell.textContent = message;

  if (canRetry) {
    const retryButton = document.createElement("button");
    retryButton.type = "button";
    retryButton.className = "btn btn-outline-primary btn-sm ms-2";
    retryButton.dataset.action = "retry-user-list";
    retryButton.textContent = "Tentar novamente";
    cell.append(retryButton);
  }

  row.append(cell);
  tableBody.append(row);
}

function renderUserDetailsRow(user) {
  const detailsRow = document.createElement("tr");
  detailsRow.className = "user-details-row";
  detailsRow.id = `user-details-${user.id}`;
  const detailsCell = document.createElement("td");
  detailsCell.colSpan = 5;
  detailsCell.append(createUserDetails(user));
  detailsRow.append(detailsCell);
  return detailsRow;
}

function renderApiUserRows(apiUsers) {
  const tableBody = pageContent.querySelector("#user-table-body");
  tableBody.replaceChildren();
  tableBody.setAttribute("aria-busy", "false");

  if (apiUsers.length === 0) {
    renderUserListState(
      usersPageData.users.length === 0
        ? "Nenhum usuário cadastrado."
        : "Nenhum usuário corresponde aos filtros."
    );
    return;
  }

  apiUsers.forEach(user => {
    const row = document.createElement("tr");
    row.className = "user-list-row";
    row.dataset.userId = user.id;
    const userCell = document.createElement("td");
    const name = document.createElement("strong");
    const statusCell = document.createElement("td");
    const groupCell = document.createElement("td");
    const credentialsCell = document.createElement("td");
    const detailsCell = document.createElement("td");
    const status = document.createElement("span");
    const statusClasses = new Map([
      ["active", "bg-success-lt"],
      ["suspended", "bg-danger-lt"]
    ]);
    const expanded = expandedUserIds.has(user.id);
    const detailsButton = document.createElement("button");

    name.textContent = user.name;
    userCell.append(name);
    status.className = `badge ${statusClasses.get(user.status) ?? "bg-secondary-lt"}`;
    status.textContent = getUserStatusLabel(user.status);
    statusCell.append(status);
    groupCell.append(getUserGroupSummary(user));
    credentialsCell.textContent = getUserCredentialSummary(user);
    detailsButton.type = "button";
    detailsButton.className = "btn btn-outline-secondary btn-sm";
    detailsButton.dataset.action = "toggle-user-details";
    detailsButton.dataset.userId = user.id;
    detailsButton.setAttribute("aria-expanded", String(expanded));
    if (expanded) {
      detailsButton.setAttribute("aria-controls", `user-details-${user.id}`);
    }
    detailsButton.textContent = expanded ? "Ocultar detalhes" : "Ver detalhes";
    detailsCell.append(detailsButton);

    row.append(userCell, statusCell, groupCell, credentialsCell, detailsCell);
    tableBody.append(row);

    if (expanded) {
      tableBody.append(renderUserDetailsRow(user));
    }
  });
}

function renderFilteredUsers() {
  const search = pageContent.querySelector("#user-search").value.trim().toLocaleLowerCase();
  const status = pageContent.querySelector("#user-status-filter").value;
  const groupId = pageContent.querySelector("#user-group-filter").value;
  const filteredUsers = usersPageData.users.filter(user => {
    const matchesSearch = user.name.toLocaleLowerCase().includes(search) ||
      user.credentials?.some(credential =>
        credential.identifier.toLocaleLowerCase().includes(search)
      );
    const matchesStatus = status === "" || user.status === status;
    const matchesGroup = groupId === "" || user.groups.some(group =>
      group.group_id === groupId
    );
    return matchesSearch && matchesStatus && matchesGroup;
  });

  const resultCount = pageContent.querySelector("[data-user-result-count]");
  resultCount.textContent = `Exibindo ${filteredUsers.length} de ${usersPageData.users.length}`;
  renderApiUserRows(filteredUsers);
}

function populateUserGroupFilter(groups) {
  const select = pageContent.querySelector("#user-group-filter");
  select.replaceChildren();
  const allGroups = document.createElement("option");
  allGroups.value = "";
  allGroups.textContent = "Todos os grupos";
  select.append(allGroups);

  groups.forEach(group => {
    const option = document.createElement("option");
    option.value = group.id;
    option.textContent = group.name;
    select.append(option);
  });
  select.disabled = false;
}

function updateUserSummary(usersResult) {
  const indicators = pageContent.querySelectorAll("[data-user-stat]");
  if (!usersResult.success) {
    indicators.forEach(indicator => {
      indicator.textContent = "Indisponível";
      indicator.dataset.state = "error";
      indicator.setAttribute("aria-busy", "false");
    });
    return;
  }

  const apiUsers = usersResult.data.users;
  const counts = {
    total: apiUsers.length,
    active: apiUsers.filter(user => user.status === "active").length,
    suspended: apiUsers.filter(user => user.status === "suspended").length
  };
  indicators.forEach(indicator => {
    indicator.textContent = String(counts[indicator.dataset.userStat]);
    indicator.dataset.state = "success";
    indicator.setAttribute("aria-busy", "false");
  });
}

function setUserSummaryLoading() {
  pageContent.querySelectorAll("[data-user-stat]").forEach(indicator => {
    indicator.textContent = "Carregando...";
    indicator.dataset.state = "loading";
    indicator.setAttribute("aria-busy", "true");
  });
}

function showUsersFeedback(messages) {
  const feedback = pageContent.querySelector(".users-feedback");
  if (messages.length === 0) {
    feedback.hidden = true;
    return;
  }

  feedback.className = "users-feedback alert alert-warning";
  feedback.textContent = messages.join(" ");
  const retryButton = document.createElement("button");
  retryButton.type = "button";
  retryButton.className = "btn btn-outline-secondary btn-sm ms-2";
  retryButton.dataset.action = "retry-user-list";
  retryButton.textContent = "Tentar novamente";
  feedback.append(retryButton);
  feedback.hidden = false;
}

function loadUsersPage(retry = false) {
  if (retry) {
    usersDataPromise = null;
    groupsDataPromise = null;
    chronoPiesDataPromise = null;
    dashboardDataPromise = null;
  }

  const requestId = ++usersPageRequestId;
  setUserSummaryLoading();
  pageContent.querySelector("#user-search").disabled = true;
  pageContent.querySelector("#user-status-filter").disabled = true;
  pageContent.querySelector("#user-group-filter").disabled = true;
  renderUserListState("Carregando usuários...", { isLoading: true });
  Promise.all([getUsersData(), getGroupsData(), getChronoPiesData()]).then(results => {
    if (requestId !== usersPageRequestId ||
        !pageContent.querySelector("#users-page")) {
      return;
    }

    const [usersResult, groupsResult, chronoPiesResult] = results;
    usersPageData = {
      users: usersResult.success ? usersResult.data.users : [],
      groups: groupsResult.success ? groupsResult.data.groups : [],
      chronoPies: chronoPiesResult.success ? chronoPiesResult.data.chrono_pies : [],
      groupsError: groupsResult.success ? null : groupsResult.error,
      chronoPiesError: chronoPiesResult.success ? null : chronoPiesResult.error
    };
    updateUserSummary(usersResult);

    const groupFilter = pageContent.querySelector("#user-group-filter");
    if (groupsResult.success) {
      populateUserGroupFilter(groupsResult.data.groups);
    } else {
      groupFilter.replaceChildren();
      const unavailable = document.createElement("option");
      unavailable.value = "";
      unavailable.textContent = "Grupos indisponíveis";
      groupFilter.append(unavailable);
      groupFilter.disabled = true;
    }

    const feedbackMessages = [];
    if (!groupsResult.success) {
      feedbackMessages.push("Não foi possível carregar os grupos; o filtro por grupo está indisponível.");
    }
    if (!chronoPiesResult.success) {
      feedbackMessages.push("Não foi possível carregar as configurações Chrono-Pie; as referências não serão resolvidas.");
    }
    showUsersFeedback(feedbackMessages);

    if (!usersResult.success) {
      renderUserListState(
        "Não foi possível carregar os usuários da API.",
        { isError: true, canRetry: true }
      );
      return;
    }

    pageContent.querySelector("#user-search").disabled = false;
    pageContent.querySelector("#user-status-filter").disabled = false;
    renderFilteredUsers();
  });
}

function showUserForm(userId = null) {
  const form = pageContent.querySelector("#user-form");
  const container = pageContent.querySelector("[data-user-form-container]");
  const button = pageContent.querySelector('[data-action="show-user-form"]');
  const user = userId ? users.find(item => item.id === userId) : null;

  if (userId && !user) {
    return;
  }

  form.reset();
  clearUserFormErrors(form);
  editingUserId = user ? user.id : null;
  pageContent.querySelector("#user-form-title").textContent = user
    ? `Editar usuário: ${user.name}`
    : "Novo usuário";
  pageContent.querySelector("[data-user-submit]").textContent = user
    ? "Salvar alterações"
    : "Cadastrar usuário";

  if (user) {
    form.elements.name.value = user.name;
    form.elements.groupId.value = user.groupId;
    form.elements.credentialType.value = user.credential.type;
    form.elements.credentialIdentifier.value = user.credential.identifier;
    GROUP_PERMISSIONS.forEach(permission => {
      form.elements[`permissionOverride-${permission.id}`].value =
        user.permissionOverrides?.[permission.id] ?? "inherit";
    });
  }

  container.hidden = false;
  button.setAttribute("aria-expanded", "true");
  updateEffectivePermissionsPreview(form);
  form.elements.name.focus();
}

function closeUserForm() {
  const form = pageContent.querySelector("#user-form");
  const container = pageContent.querySelector("[data-user-form-container]");
  const button = pageContent.querySelector('[data-action="show-user-form"]');

  form.reset();
  clearUserFormErrors(form);
  container.hidden = true;
  editingUserId = null;
  pageContent.querySelector("#user-form-title").textContent = "Novo usuário";
  pageContent.querySelector("[data-user-submit]").textContent = "Cadastrar usuário";
  button.setAttribute("aria-expanded", "false");
  updateEffectivePermissionsPreview(form);
  button.focus();
}

function getUserFormValues(form) {
  const permissionOverrides = {};

  GROUP_PERMISSIONS.forEach(permission => {
    permissionOverrides[permission.id] =
      form.elements[`permissionOverride-${permission.id}`].value;
  });

  return {
    name: form.elements.name.value.trim(),
    groupId: form.elements.groupId.value,
    credentialType: form.elements.credentialType.value,
    credentialIdentifier: form.elements.credentialIdentifier.value.trim(),
    permissionOverrides
  };
}

function updateEffectivePermissionsPreview(form) {
  const group = groups.find(item => item.id === form.elements.groupId.value);
  const summary = pageContent.querySelector("[data-effective-permissions-summary]");
  const list = pageContent.querySelector("#effective-permissions-list");

  list.replaceChildren();

  if (!group) {
    summary.textContent = "Selecione um grupo para visualizar as permissões efetivas.";
    return;
  }

  const values = getUserFormValues(form);
  const effectivePermissions = new Set(
    calculateEffectivePermissions(values, group)
  );
  summary.textContent =
    `Grupo: ${group.name}. Cadastrar só é efetiva quando Configurar também está efetiva.`;

  GROUP_PERMISSIONS.forEach(permission => {
    const item = document.createElement("li");
    const label = document.createElement("span");
    const effectiveStatus = document.createElement("span");
    const overrideStatus = document.createElement("span");
    const override = values.permissionOverrides[permission.id];
    const overrideOption = PERMISSION_OVERRIDE_OPTIONS.find(option =>
      option.value === override
    );
    const isEffective = effectivePermissions.has(permission.id);

    item.className = "list-group-item d-flex flex-wrap gap-2 justify-content-between align-items-center";
    label.textContent = permission.label;
    effectiveStatus.className = `badge ${isEffective ? "bg-success-lt" : "bg-secondary-lt"}`;
    effectiveStatus.textContent = isEffective ? "Efetiva" : "Não efetiva";
    overrideStatus.className = `badge ${override === "inherit" ? "bg-azure-lt" : "bg-warning-lt"}`;
    overrideStatus.textContent = overrideOption
      ? overrideOption.label
      : "Opção inválida";

    item.append(label, effectiveStatus, overrideStatus);

    if (permission.id === "register" &&
        override === "grant" &&
        !isEffective) {
      const dependencyNote = document.createElement("small");
      dependencyNote.className = "w-100 text-secondary";
      dependencyNote.textContent = "Não efetiva: exige Configurar.";
      item.append(dependencyNote);
    }

    list.append(item);
  });
}

function synchronizeUserPermissionOverrides(form, permissionId) {
  const registerOverride = form.elements["permissionOverride-register"];
  const configureOverride = form.elements["permissionOverride-configure"];

  if (permissionId === "register" && registerOverride.value === "grant") {
    configureOverride.value = "grant";
  } else if (permissionId === "configure" && configureOverride.value === "deny") {
    registerOverride.value = "deny";
  }
}

function clearUserFormErrors(form) {
  form.querySelectorAll(".is-invalid").forEach(field => {
    field.classList.remove("is-invalid");
    field.setAttribute("aria-invalid", "false");
  });
  form.querySelectorAll(".invalid-feedback").forEach(message => {
    message.textContent = "";
  });
}

function setUserFieldError(form, fieldName, message) {
  const field = form.elements[fieldName];
  const error = form.querySelector(`#${field.id}-error`);

  field.classList.add("is-invalid");
  field.setAttribute("aria-invalid", "true");
  error.textContent = message;
}

function validateUserForm(form, values) {
  clearUserFormErrors(form);
  let firstInvalidField;

  const setError = (fieldName, message) => {
    setUserFieldError(form, fieldName, message);
    firstInvalidField ||= form.elements[fieldName];
  };

  if (!values.name) {
    setError("name", "Informe o nome completo.");
  }
  if (!groups.some(group => group.id === values.groupId)) {
    setError("groupId", "Selecione um grupo válido.");
  }
  if (!CREDENTIAL_TYPES.includes(values.credentialType)) {
    setError("credentialType", "Selecione o tipo de credencial.");
  }
  if (!values.credentialIdentifier) {
    setError("credentialIdentifier", "Informe o identificador da credencial.");
  } else if (CREDENTIAL_TYPES.includes(values.credentialType) && users.some(user =>
    user.id !== editingUserId &&
    user.credential.type === values.credentialType &&
    user.credential.identifier.trim().toLocaleLowerCase() ===
    values.credentialIdentifier.toLocaleLowerCase()
  )) {
    setError("credentialIdentifier", "Este identificador de credencial já está cadastrado.");
  }
  GROUP_PERMISSIONS.forEach(permission => {
    if (!PERMISSION_OVERRIDE_VALUES.includes(values.permissionOverrides[permission.id])) {
      setError(
        `permissionOverride-${permission.id}`,
        "Selecione uma opção válida para esta permissão."
      );
    }
  });

  if (firstInvalidField) {
    firstInvalidField.focus();
    return false;
  }

  return true;
}

function saveUser(values) {
  const existingUser = users.find(user => user.id === editingUserId);
  const userData = {
    name: values.name,
    groupId: values.groupId,
    credential: {
      type: values.credentialType,
      identifier: values.credentialIdentifier
    },
    permissionOverrides: { ...values.permissionOverrides }
  };

  if (existingUser) {
    Object.assign(existingUser, userData);
    return `Usuário ${values.name} atualizado com sucesso.`;
  }

  users.push({
    id: `user-${nextUserId++}`,
    ...userData,
    active: true
  });
  return `Usuário ${values.name} cadastrado com sucesso.`;
}

function showUserFeedback(message) {
  const feedback = pageContent.querySelector("#user-feedback");
  feedback.textContent = message;
  feedback.hidden = false;
}

function removeUser(userId) {
  const userIndex = users.findIndex(user => user.id === userId);

  if (userIndex === -1) {
    return;
  }

  const [user] = users.splice(userIndex, 1);
  renderUserRows();
  showUserFeedback(`Usuário ${user.name} removido.`);
}

// Tela de grupos
function renderGroups() {
  return `
    <div id="groups-page">
      <header class="page-heading groups-page-heading">
        <h2 class="page-title">Grupos e permissões</h2>
        <p class="page-description">Consulte grupos, cargos, permissões e períodos configurados.</p>
      </header>

      <section class="groups-summary" aria-label="Resumo de grupos">
        <article class="summary-card">
          <span class="summary-card__label">Total de grupos</span>
          <strong class="summary-card__value" data-group-stat="groups" aria-live="polite" aria-busy="true">Carregando...</strong>
        </article>
        <article class="summary-card">
          <span class="summary-card__label">Total de cargos</span>
          <strong class="summary-card__value" data-group-stat="roles" aria-live="polite" aria-busy="true">Carregando...</strong>
        </article>
      </section>

      <div class="groups-feedback alert" role="status" aria-live="polite" hidden></div>

      <section class="card groups-list-card" aria-label="Lista de grupos">
        <div class="card-header">
          <h3 class="card-title">Grupos cadastrados</h3>
          <span class="text-secondary" data-group-result-count></span>
        </div>

        <div class="table-responsive">
          <table class="table table-vcenter card-table groups-table">
            <thead>
              <tr>
                <th>Grupo</th>
                <th>Rank do grupo</th>
                <th>Cargos</th>
                <th>Chrono-Pie</th>
                <th><span class="visually-hidden">Detalhes</span></th>
              </tr>
            </thead>
            <tbody id="group-table-body" aria-live="polite" aria-busy="true"></tbody>
          </table>
        </div>
      </div>
    </div>
  `;
}

function updateGroupsSummary(groupsResult) {
  const indicators = pageContent.querySelectorAll("[data-group-stat]");
  if (!groupsResult.success) {
    indicators.forEach(indicator => {
      indicator.textContent = "Indisponível";
      indicator.dataset.state = "error";
      indicator.setAttribute("aria-busy", "false");
    });
    return;
  }

  const apiGroups = groupsResult.data.groups;
  const counts = {
    groups: apiGroups.length,
    roles: apiGroups.reduce((total, group) => total + Object.keys(group.roles).length, 0)
  };
  indicators.forEach(indicator => {
    indicator.textContent = String(counts[indicator.dataset.groupStat]);
    indicator.dataset.state = "success";
    indicator.setAttribute("aria-busy", "false");
  });
}

function showGroupsFeedback(message, { isError = false, retryAction = null } = {}) {
  const feedback = pageContent.querySelector(".groups-feedback");
  feedback.replaceChildren();

  if (!message) {
    feedback.hidden = true;
    return;
  }

  feedback.className = `groups-feedback alert ${isError ? "alert-danger" : "alert-warning"}`;
  feedback.append(document.createTextNode(message));

  if (retryAction) {
    const retryButton = document.createElement("button");
    retryButton.type = "button";
    retryButton.className = "btn btn-outline-secondary btn-sm ms-2";
    retryButton.dataset.action = retryAction;
    retryButton.textContent = "Tentar novamente";
    feedback.append(retryButton);
  }

  feedback.hidden = false;
}

function renderGroupListState(message, { isError = false, isLoading = false, canRetry = false } = {}) {
  const tableBody = pageContent.querySelector("#group-table-body");
  tableBody.replaceChildren();
  tableBody.setAttribute("aria-busy", String(isLoading));

  const row = document.createElement("tr");
  const cell = document.createElement("td");
  cell.colSpan = 5;
  cell.className = `text-center py-4 ${isError ? "text-danger" : "text-secondary"}`;
  cell.setAttribute("role", "status");
  cell.textContent = message;

  if (canRetry) {
    const retryButton = document.createElement("button");
    retryButton.type = "button";
    retryButton.className = "btn btn-outline-primary btn-sm ms-2";
    retryButton.dataset.action = "retry-groups";
    retryButton.textContent = "Tentar novamente";
    cell.append(retryButton);
  }

  row.append(cell);
  tableBody.append(row);
}

function groupHasResolvableChronoReference(group) {
  return [
    group.chrono_pie,
    ...Object.values(group.roles).map(role => role.chrono_pie)
  ].some(reference => typeof reference === "string" && reference !== "default");
}

function appendGroupChronoReference(container, label, reference) {
  const referenceSection = document.createElement("section");
  referenceSection.className = "user-chrono-reference";
  const heading = document.createElement("h6");
  heading.textContent = label;
  referenceSection.append(heading);
  appendDetailField(
    referenceSection,
    "Referência",
    reference === null ? "null" : String(reference)
  );

  if (reference === null) {
    container.append(referenceSection);
    return;
  }

  if (reference === "default") {
    const note = document.createElement("p");
    note.className = "user-detail-note";
    note.textContent = "Referência especial; a configuração efetiva não é exibida.";
    referenceSection.append(note);
    container.append(referenceSection);
    return;
  }

  if (groupsPageData.chronoPiesStatus === "loading" ||
      groupsPageData.chronoPiesStatus === "idle") {
    const note = document.createElement("p");
    note.className = "user-detail-note";
    note.textContent = "Carregando configurações temporais...";
    referenceSection.append(note);
    container.append(referenceSection);
    return;
  }

  if (groupsPageData.chronoPiesStatus === "error") {
    const note = document.createElement("p");
    note.className = "user-detail-note";
    note.textContent = "As configurações temporais não puderam ser resolvidas.";
    referenceSection.append(note);
    container.append(referenceSection);
    return;
  }

  const chronoPie = groupsPageData.chronoPies.find(item => item.id === reference);
  if (!chronoPie) {
    const note = document.createElement("p");
    note.className = "user-detail-note";
    note.textContent = "Nenhuma configuração com esta referência foi retornada pela API.";
    referenceSection.append(note);
    container.append(referenceSection);
    return;
  }

  appendDetailField(referenceSection, "Fuso horário", chronoPie.timezone);
  chronoPie.periods.forEach(period => {
    const periodSection = document.createElement("div");
    periodSection.className = "user-chrono-period";
    const periodHeading = document.createElement("h6");
    periodHeading.textContent = period.id;
    periodSection.append(periodHeading);
    appendDetailField(
      periodSection,
      "Dias",
      period.days.map(day => weekdayLabels.get(day) ?? day).join(", ")
    );

    const hours = document.createElement("div");
    hours.className = "user-chrono-hours";
    appendDetailField(hours, "Início", period.start);
    appendDetailField(hours, "Fim", period.end);
    periodSection.append(hours);
    appendDetailValues(periodSection, "Permissões", period.permissions);
    referenceSection.append(periodSection);
  });
  container.append(referenceSection);
}

function createGroupDetails(group) {
  const panel = document.createElement("div");
  panel.className = "user-detail-panel group-detail-panel";

  const identity = document.createElement("section");
  identity.className = "user-detail-section group-detail-section";
  const identityHeading = document.createElement("h4");
  identityHeading.textContent = "Identificação do grupo";
  identity.append(identityHeading);
  appendDetailField(identity, "UUID", group.id);
  appendDetailField(identity, "Rank do grupo", String(group.rank));
  appendGroupChronoReference(identity, "Chrono-Pie do grupo", group.chrono_pie);

  const rolesSection = document.createElement("section");
  rolesSection.className = "user-detail-section group-detail-section";
  const rolesHeading = document.createElement("h4");
  rolesHeading.textContent = "Cargos e permissões";
  rolesSection.append(rolesHeading);

  const roles = Object.entries(group.roles);
  if (roles.length === 0) {
    appendDetailField(rolesSection, "Cargos", "Nenhum cargo retornado pela API.");
  }

  roles.forEach(([roleName, role]) => {
    const roleCard = document.createElement("section");
    roleCard.className = "user-association group-role-card";
    const roleHeading = document.createElement("h5");
    roleHeading.textContent = getRoleLabel(roleName);
    roleCard.append(roleHeading);
    appendDetailField(roleCard, "Rank do cargo", String(role.rank));
    appendDetailValues(roleCard, "Permissões", role.permissions);
    appendGroupChronoReference(
      roleCard,
      `Chrono-Pie do cargo ${getRoleLabel(roleName)}`,
      role.chrono_pie
    );
    rolesSection.append(roleCard);
  });

  panel.append(identity, rolesSection);
  return panel;
}

function renderGroupDetailsRow(group) {
  const detailsRow = document.createElement("tr");
  detailsRow.className = "group-details-row";
  detailsRow.id = `group-details-${group.id}`;
  const detailsCell = document.createElement("td");
  detailsCell.colSpan = 5;
  detailsCell.append(createGroupDetails(group));
  detailsRow.append(detailsCell);
  return detailsRow;
}

function renderGroupRows() {
  const tableBody = pageContent.querySelector("#group-table-body");
  tableBody.replaceChildren();
  tableBody.setAttribute("aria-busy", "false");

  const apiGroups = groupsPageData.groups;
  pageContent.querySelector("[data-group-result-count]").textContent =
    `${apiGroups.length} ${apiGroups.length === 1 ? "grupo" : "grupos"}`;

  if (apiGroups.length === 0) {
    renderGroupListState("Nenhum grupo cadastrado.");
    return;
  }

  apiGroups.forEach(group => {
    const row = document.createElement("tr");
    const nameCell = document.createElement("td");
    const rankCell = document.createElement("td");
    const rolesCell = document.createElement("td");
    const chronoPieCell = document.createElement("td");
    const detailsCell = document.createElement("td");
    const rankBadge = document.createElement("span");
    const rolesBadge = document.createElement("span");
    const chronoPieBadge = document.createElement("span");
    const detailsButton = document.createElement("button");
    const expanded = expandedGroupIds.has(group.id);

    row.className = "group-list-row";
    row.dataset.groupId = group.id;
    nameCell.textContent = group.name;
    rankBadge.className = "badge bg-secondary-lt";
    rankBadge.textContent = String(group.rank);
    rankCell.append(rankBadge);
    rolesBadge.className = "badge bg-secondary-lt";
    rolesBadge.textContent = String(Object.keys(group.roles).length);
    rolesCell.append(rolesBadge);
    chronoPieBadge.className = "badge bg-secondary-lt";
    chronoPieBadge.textContent = group.chrono_pie === null ? "null" : "Referência definida";
    chronoPieCell.append(chronoPieBadge);

    detailsButton.type = "button";
    detailsButton.className = "btn btn-outline-secondary btn-sm";
    detailsButton.dataset.action = "toggle-group-details";
    detailsButton.dataset.groupId = group.id;
    detailsButton.setAttribute("aria-expanded", String(expanded));
    if (expanded) {
      detailsButton.setAttribute("aria-controls", `group-details-${group.id}`);
    }
    detailsButton.textContent = expanded ? "Ocultar detalhes" : "Ver detalhes";
    detailsCell.append(detailsButton);

    row.append(nameCell, rankCell, rolesCell, chronoPieCell, detailsCell);
    tableBody.append(row);

    if (expanded) {
      tableBody.append(renderGroupDetailsRow(group));
    }
  });
}

function loadGroupChronoPies(retry = false) {
  if (retry) {
    chronoPiesDataPromise = null;
  }

  const pageRequestId = groupsPageRequestId;
  const requestId = ++groupsChronoRequestId;
  groupsPageData.chronoPiesStatus = "loading";
  showGroupsFeedback("Carregando configurações temporais...");
  renderGroupRows();

  getChronoPiesData().then(result => {
    if (requestId !== groupsChronoRequestId ||
        pageRequestId !== groupsPageRequestId ||
        !pageContent.querySelector("#groups-page")) {
      return;
    }

    if (!result.success) {
      groupsPageData.chronoPiesStatus = "error";
      const errorMessage = result.error instanceof Error ? ` ${result.error.message}` : "";
      showGroupsFeedback(
        `Não foi possível carregar as configurações temporais; as referências permanecem sem resolução.${errorMessage}`,
        { isError: true, retryAction: "retry-group-chrono" }
      );
      renderGroupRows();
      return;
    }

    groupsPageData.chronoPies = result.data.chrono_pies;
    groupsPageData.chronoPiesStatus = "success";
    showGroupsFeedback("");
    renderGroupRows();
  });
}

function loadGroupsPage(retry = false) {
  if (retry) {
    groupsDataPromise = null;
  }

  const requestId = ++groupsPageRequestId;
  groupsPageData = {
    groups: [],
    chronoPies: [],
    chronoPiesStatus: "idle"
  };
  pageContent.querySelectorAll("[data-group-stat]").forEach(indicator => {
    indicator.textContent = "Carregando...";
    indicator.dataset.state = "loading";
    indicator.setAttribute("aria-busy", "true");
  });
  showGroupsFeedback("");
  renderGroupListState("Carregando grupos...", { isLoading: true });

  getGroupsData().then(result => {
    if (requestId !== groupsPageRequestId ||
        !pageContent.querySelector("#groups-page")) {
      return;
    }

    updateGroupsSummary(result);
    if (!result.success) {
      const errorMessage = result.error instanceof Error ? ` ${result.error.message}` : "";
      showGroupsFeedback(
        `Não foi possível carregar os grupos da API.${errorMessage}`,
        { isError: true }
      );
      renderGroupListState(
        "A lista de grupos está indisponível.",
        { isError: true, canRetry: true }
      );
      return;
    }

    groupsPageData.groups = result.data.groups;
    renderGroupRows();
    const expandedGroup = groupsPageData.groups.find(group =>
      expandedGroupIds.has(group.id) && groupHasResolvableChronoReference(group)
    );
    if (expandedGroup) {
      loadGroupChronoPies();
    }
  });
}

function openGroupForm(groupId = null) {
  const form = pageContent.querySelector("#group-form");
  const container = pageContent.querySelector("[data-group-form-container]");
  const newGroupButton = pageContent.querySelector('[data-action="show-group-form"]');
  const group = groupId ? groups.find(item => item.id === groupId) : null;

  if (groupId && !group) {
    return;
  }

  form.reset();
  clearGroupFormErrors(form);
  editingGroupId = group ? group.id : null;
  pageContent.querySelector("#group-form-title").textContent = group
    ? `Editar grupo: ${group.name}`
    : "Novo grupo";
  pageContent.querySelector("[data-group-submit]").textContent = group
    ? "Salvar alterações"
    : "Cadastrar grupo";

  if (group) {
    form.elements.name.value = group.name;
    GROUP_PERMISSIONS.forEach(permission => {
      form.elements[`permission-${permission.id}`].checked =
        group.permissions.includes(permission.id);
    });
    form.elements.chronoEnabled.checked = group.chronoAllow.enabled;
    form.elements.startTime.value = group.chronoAllow.start;
    form.elements.endTime.value = group.chronoAllow.end;
  }

  updateGroupFormDependencies(form);
  container.hidden = false;
  newGroupButton.setAttribute("aria-expanded", "true");
  form.elements.name.focus();
}

function closeGroupForm() {
  const form = pageContent.querySelector("#group-form");
  const container = pageContent.querySelector("[data-group-form-container]");
  const newGroupButton = pageContent.querySelector('[data-action="show-group-form"]');

  form.reset();
  clearGroupFormErrors(form);
  updateGroupFormDependencies(form);
  container.hidden = true;
  editingGroupId = null;
  pageContent.querySelector("#group-form-title").textContent = "Novo grupo";
  pageContent.querySelector("[data-group-submit]").textContent = "Cadastrar grupo";
  newGroupButton.setAttribute("aria-expanded", "false");
  newGroupButton.focus();
}

function updateGroupFormDependencies(form) {
  const registerPermission = form.elements["permission-register"];
  const configurePermission = form.elements["permission-configure"];
  const chronoEnabled = form.elements.chronoEnabled.checked;

  if (registerPermission.checked) {
    configurePermission.checked = true;
  }
  configurePermission.disabled = registerPermission.checked;

  const timeFields = form.querySelector("[data-chrono-fields]");
  timeFields.hidden = !chronoEnabled;
  form.elements.startTime.required = chronoEnabled;
  form.elements.endTime.required = chronoEnabled;

  if (!chronoEnabled) {
    form.elements.startTime.value = "";
    form.elements.endTime.value = "";
  }
}

function clearGroupFormErrors(form) {
  form.querySelectorAll(".is-invalid").forEach(field => {
    field.classList.remove("is-invalid");
    field.setAttribute("aria-invalid", "false");
  });
  form.querySelectorAll(".invalid-feedback").forEach(message => {
    message.textContent = "";
    message.classList.remove("d-block");
  });
}

function setGroupFieldError(form, fieldName, message) {
  const field = form.elements[fieldName];
  const error = form.querySelector(`#${field.id}-error`);

  field.classList.add("is-invalid");
  field.setAttribute("aria-invalid", "true");
  error.textContent = message;
}

function validateGroupForm(form, values) {
  clearGroupFormErrors(form);
  let firstInvalidField;

  const setError = (fieldName, message) => {
    setGroupFieldError(form, fieldName, message);
    firstInvalidField ||= form.elements[fieldName];
  };

  if (!values.name) {
    setError("name", "Informe o nome do grupo.");
  } else if (groups.some(group =>
    group.id !== editingGroupId &&
    group.name.trim().toLocaleLowerCase() === values.name.toLocaleLowerCase()
  )) {
    setError("name", "Já existe um grupo com este nome.");
  }

  if (values.permissions.includes("register") &&
      !values.permissions.includes("configure")) {
    const error = form.querySelector("#group-permissions-error");
    const registerPermission = form.elements["permission-register"];
    registerPermission.classList.add("is-invalid");
    registerPermission.setAttribute("aria-invalid", "true");
    error.classList.add("d-block");
    error.textContent = "A permissão Cadastrar exige Configurar.";
    firstInvalidField ||= registerPermission;
  }

  if (values.chronoEnabled) {
    const timePattern = /^(?:[01]\d|2[0-3]):[0-5]\d$/;

    if (!timePattern.test(values.startTime)) {
      setError("startTime", "Informe um horário inicial válido no formato 24 horas.");
    }
    if (!timePattern.test(values.endTime)) {
      setError("endTime", "Informe um horário final válido no formato 24 horas.");
    } else if (values.startTime === values.endTime) {
      setError("endTime", "O horário inicial e o final devem ser diferentes.");
    }
  }

  if (firstInvalidField) {
    firstInvalidField.focus();
    return false;
  }

  return true;
}

function getGroupFormValues(form) {
  return {
    name: form.elements.name.value.trim(),
    permissions: GROUP_PERMISSIONS
      .filter(permission => form.elements[`permission-${permission.id}`].checked)
      .map(permission => permission.id),
    chronoEnabled: form.elements.chronoEnabled.checked,
    startTime: form.elements.startTime.value,
    endTime: form.elements.endTime.value
  };
}

function saveGroup(values) {
  const groupData = {
    name: values.name,
    permissions: values.permissions,
    chronoAllow: {
      enabled: values.chronoEnabled,
      start: values.chronoEnabled ? values.startTime : "",
      end: values.chronoEnabled ? values.endTime : ""
    }
  };
  const existingGroup = groups.find(group => group.id === editingGroupId);

  if (existingGroup) {
    Object.assign(existingGroup, groupData);
    return "Grupo atualizado com sucesso.";
  }

  groups.push({
    id: `group-${nextGroupId++}`,
    ...groupData
  });
  return "Grupo cadastrado com sucesso.";
}

function showGroupFeedback(message, isError = false) {
  const feedback = pageContent.querySelector("#group-feedback");
  feedback.className = `alert ${isError ? "alert-danger" : "alert-success"}`;
  feedback.textContent = message;
  feedback.hidden = false;
}

function removeGroup(groupId) {
  const groupIndex = groups.findIndex(group => group.id === groupId);

  if (groupIndex === -1) {
    return;
  }

  const group = groups[groupIndex];
  const associatedUsers = users.filter(user => user.groupId === group.id);

  if (associatedUsers.length > 0) {
    showGroupFeedback(
      `Não é possível excluir "${group.name}": ${associatedUsers.length} usuário(s) ainda estão associados a este grupo.`,
      true
    );
    return;
  }

  if (!window.confirm(`Deseja excluir o grupo "${group.name}"?`)) {
    return;
  }

  groups.splice(groupIndex, 1);
  renderGroupRows();
  showGroupFeedback(`Grupo "${group.name}" excluído.`);
}

// Tela de preferências
function renderPreferences() {
  return `
    <section id="preferences-page">
      <div class="page-heading">
        <h2 class="page-title">Preferências armazenadas</h2>
        <p class="page-description">
          Consulte a configuração registrada no Permission Engine.
        </p>
      </div>

      <div id="preferences-feedback" class="preferences-feedback alert alert-danger" role="alert" hidden></div>

      <div class="row row-cards preferences-grid" aria-busy="true">
        <div class="col-12 col-lg-6">
          <section class="card preferences-card" aria-labelledby="preferences-connectivity-title">
            <div class="card-header">
              <h3 id="preferences-connectivity-title" class="card-title">Conectividade</h3>
            </div>
            <div class="card-body">
              <dl class="preferences-fields">
                <div class="preferences-field">
                  <dt>Preferência de conexão web</dt>
                  <dd>
                    <span class="preferences-value" data-preference-value="s_web_connection" data-state="loading" aria-live="polite">Carregando...</span>
                  </dd>
                </div>
                <div class="preferences-field">
                  <dt>Rede Wi-Fi (SSID)</dt>
                  <dd>
                    <span class="preferences-value" data-preference-value="network_ssid" data-state="loading" aria-live="polite">Carregando...</span>
                  </dd>
                </div>
                <div class="preferences-field">
                  <dt>Senha da rede</dt>
                  <dd>
                    <span class="preferences-value" data-preference-value="network_password_configured" data-state="loading" aria-live="polite">Carregando...</span>
                  </dd>
                </div>
              </dl>
              <p class="preferences-note">
                O firmware usa uma configuração de Wi-Fi separada na inicialização.
              </p>
            </div>
          </section>
        </div>

        <div class="col-12 col-lg-6">
          <section class="card preferences-card" aria-labelledby="preferences-mode-title">
            <div class="card-header">
              <h3 id="preferences-mode-title" class="card-title">Modo de operação</h3>
            </div>
            <div class="card-body">
              <dl class="preferences-fields">
                <div class="preferences-field">
                  <dt>Modo atual</dt>
                  <dd>
                    <span class="preferences-value" data-preference-value="current_mode" data-state="loading" aria-live="polite">Carregando...</span>
                  </dd>
                </div>
              </dl>
            </div>
          </section>
        </div>
      </div>
    </section>
  `;
}

function setPreferencesValue(field, text, state, badgeClass = "") {
  const value = pageContent.querySelector(`[data-preference-value="${field}"]`);
  value.textContent = text;
  value.dataset.state = state;
  value.className = "preferences-value";

  if (badgeClass) {
    value.classList.add("badge", badgeClass);
  }
}

function setPreferencesLoadingState() {
  pageContent.querySelector(".preferences-grid").setAttribute("aria-busy", "true");
  pageContent.querySelector("#preferences-feedback").hidden = true;
  [
    "s_web_connection",
    "network_ssid",
    "network_password_configured",
    "current_mode"
  ].forEach(field => setPreferencesValue(field, "Carregando...", "loading"));
}

function showPreferencesLoadError(error) {
  const message = error instanceof Error ? error.message : "Erro desconhecido.";
  const feedback = pageContent.querySelector("#preferences-feedback");
  const retryButton = document.createElement("button");

  pageContent.querySelector(".preferences-grid").setAttribute("aria-busy", "false");
  [
    "s_web_connection",
    "network_ssid",
    "network_password_configured",
    "current_mode"
  ].forEach(field => setPreferencesValue(field, "Indisponível", "error"));
  feedback.replaceChildren(
    document.createTextNode(`Não foi possível carregar as preferências. ${message} `)
  );
  retryButton.type = "button";
  retryButton.className = "btn btn-outline-danger btn-sm";
  retryButton.dataset.action = "retry-preferences";
  retryButton.textContent = "Tentar novamente";
  feedback.append(retryButton);
  feedback.hidden = false;
}

function renderPreferencesData(preferences) {
  const ssid = preferences.network_ssid;
  const passwordConfigured = preferences.network_password_configured;
  const mode = preferenceModeLabels.get(preferences.current_mode) ??
    (preferences.current_mode.trim() === "" ? "Não informado" : preferences.current_mode);

  pageContent.querySelector(".preferences-grid").setAttribute("aria-busy", "false");
  pageContent.querySelector("#preferences-feedback").hidden = true;
  setPreferencesValue(
    "s_web_connection",
    preferences.s_web_connection ? "Habilitado" : "Desabilitado",
    "success",
    preferences.s_web_connection ? "bg-success-lt" : "bg-secondary-lt"
  );
  if (ssid === null) {
    setPreferencesValue("network_ssid", "Indisponível", "unavailable");
  } else {
    setPreferencesValue("network_ssid", ssid.trim() === "" ? "Não informado" : ssid, "success");
  }
  if (passwordConfigured === null) {
    setPreferencesValue("network_password_configured", "Indisponível", "unavailable");
  } else {
    setPreferencesValue(
      "network_password_configured",
      passwordConfigured ? "Configurada" : "Não configurada",
      "success",
      passwordConfigured ? "bg-success-lt" : "bg-secondary-lt"
    );
  }
  setPreferencesValue("current_mode", mode, "success", "bg-blue-lt");
}

function loadPreferencesPage(retry = false) {
  if (retry) {
    preferencesDataPromise = null;
  }

  const requestId = ++preferencesPageRequestId;
  setPreferencesLoadingState();

  getPreferencesData().then(result => {
    if (requestId !== preferencesPageRequestId ||
        !pageContent.querySelector("#preferences-page")) {
      return;
    }

    if (!result.success) {
      showPreferencesLoadError(result.error);
      return;
    }

    renderPreferencesData(result.data.preferences);
  });
}

// Tela de histórico
function renderHistory() {
  return `
    <section id="history-page">
      <div class="page-heading">
        <h2 class="page-title">Histórico de Acessos</h2>
        <p class="page-description">
          Consulte os eventos registrados no sistema.
        </p>
      </div>

      <section class="history-summary" aria-label="Resumo do histórico">
        <article class="summary-card history-total-card">
          <span class="summary-card__label">Registros encontrados</span>
          <strong class="summary-card__value" data-history-total data-state="loading" aria-busy="true">
            Carregando...
          </strong>
        </article>
        <section class="history-event-summary" aria-labelledby="history-event-summary-title">
          <h3 id="history-event-summary-title" class="subheader">Contagem por evento</h3>
          <div id="history-event-counts" class="history-event-counts" aria-live="polite">
            <p class="text-secondary mb-0">Carregando contagens...</p>
          </div>
        </section>
      </section>

      <div id="history-feedback" class="history-feedback alert alert-danger" role="alert" hidden></div>
      <div id="history-user-feedback" class="history-user-feedback alert alert-warning" role="status" hidden></div>

      <section class="filter-toolbar history-filters" aria-label="Filtros do histórico">
        <div class="history-search-field">
          <label class="form-label" for="history-search">Pesquisar</label>
          <input
            id="history-search"
            class="form-control"
            type="search"
            placeholder="Nome, UUID ou evento"
            autocomplete="off"
            disabled
          >
        </div>
        <div>
          <label class="form-label" for="history-event-filter">Tipo de evento</label>
          <select id="history-event-filter" class="form-select" disabled>
            <option value="">Todos os eventos</option>
          </select>
        </div>
        <div>
          <label class="form-label" for="history-date-from">Data inicial</label>
          <input id="history-date-from" class="form-control" type="date" disabled>
        </div>
        <div>
          <label class="form-label" for="history-date-to">Data final</label>
          <input id="history-date-to" class="form-control" type="date" disabled>
        </div>
        <p class="history-filter-note">
          O período considera a data informada no timestamp; registros sem data interpretável não correspondem a um intervalo.
        </p>
      </section>

      <div class="card history-list-card">
        <div class="card-header">
          <h3 class="card-title">Registros de eventos</h3>
          <span data-history-result-count aria-live="polite">Carregando registros...</span>
        </div>

        <div class="table-responsive">
          <table class="table table-vcenter card-table history-table">
            <thead>
              <tr>
                <th>Data e horário</th>
                <th>Evento</th>
                <th>Usuário</th>
                <th>Credencial</th>
                <th>IPv4 de origem</th>
              </tr>
            </thead>
            <tbody id="history-table-body" aria-live="polite" aria-busy="true"></tbody>
          </table>
        </div>
      </div>
    </section>
  `;
}

function getHistoryTimestampInfo(timestamp) {
  if (timestamp === null) {
    return { display: "Data indisponível", dateValue: null, sortValue: null, valid: false };
  }
  const match = timestamp.match(
    /^(\d{4})-(\d{2})-(\d{2})T(\d{2}):(\d{2})(?::(\d{2})(?:\.(\d+))?)?(Z|[+-]\d{2}:\d{2})?$/i
  );

  if (!match) {
    return {
      display: "Data não pôde ser interpretada",
      dateValue: null,
      sortValue: null,
      valid: false
    };
  }

  const year = Number(match[1]);
  const month = Number(match[2]);
  const day = Number(match[3]);
  const hour = Number(match[4]);
  const minute = Number(match[5]);
  const second = Number(match[6] ?? "0");
  const timezone = match[8];
  const date = new Date(Date.UTC(year, month, 0));
  const daysInMonth = date.getUTCDate();

  if (month < 1 ||
      month > 12 ||
      day < 1 ||
      day > daysInMonth ||
      hour > 23 ||
      minute > 59 ||
      second > 59) {
    return {
      display: "Data não pôde ser interpretada",
      dateValue: null,
      sortValue: null,
      valid: false
    };
  }

  let sortValue = null;
  let timezoneLabel = "fuso não informado";

  if (timezone) {
    sortValue = Date.parse(timestamp);
    if (!Number.isFinite(sortValue)) {
      return {
        display: "Data não pôde ser interpretada",
        dateValue: null,
        sortValue: null,
        valid: false
      };
    }

    timezoneLabel = timezone.toUpperCase() === "Z"
      ? "UTC"
      : `UTC${timezone}`;
  }

  return {
    display: `${match[3]}/${match[2]}/${match[1]} ${match[4]}:${match[5]} (${timezoneLabel})`,
    dateValue: `${match[1]}-${match[2]}-${match[3]}`,
    sortValue,
    valid: true
  };
}

function getHistoryEventLabel(event) {
  return logEventLabels.get(event) ?? event;
}

function setHistoryFiltersDisabled(disabled) {
  pageContent.querySelectorAll(
    "#history-search, #history-event-filter, #history-date-from, #history-date-to"
  ).forEach(control => {
    control.disabled = disabled;
  });
}

function showHistoryTableMessage(message, isError = false) {
  const tableBody = pageContent.querySelector("#history-table-body");
  const row = document.createElement("tr");
  const cell = appendAccessCell(row, message);
  cell.colSpan = 5;
  cell.className = `text-center py-4 ${isError ? "text-danger" : "text-secondary"}`;
  tableBody.replaceChildren(row);
}

function populateHistoryEventFilter() {
  const filter = pageContent.querySelector("#history-event-filter");
  const selectedEvent = filter.value;
  const events = [...new Set(historyPageData.logs.map(log => log.event))];
  const allOption = document.createElement("option");
  allOption.value = "";
  allOption.textContent = "Todos os eventos";
  filter.replaceChildren(allOption);

  events.forEach(event => {
    const option = document.createElement("option");
    option.value = event;
    option.textContent = getHistoryEventLabel(event);
    filter.append(option);
  });

  filter.value = events.includes(selectedEvent) ? selectedEvent : "";
  filter.disabled = historyPageData.logsStatus !== "success" || events.length === 0;
}

function getOrderedLogEntries(logs, usersById) {
  return logs
    .map((log, index) => ({
      log,
      index,
      timestamp: getHistoryTimestampInfo(log.timestamp),
      actorLabel: log.user_id === null ? "Não informado"
        : log.user_id === "system" ? "Sistema"
        : usersById.get(log.user_id)?.name ?? log.user_id
    }))
    .sort((first, second) => {
      if (first.timestamp.sortValue === null && second.timestamp.sortValue === null) {
        return first.index - second.index;
      }
      if (first.timestamp.sortValue === null) {
        return 1;
      }
      if (second.timestamp.sortValue === null) {
        return -1;
      }
      return second.timestamp.sortValue - first.timestamp.sortValue || first.index - second.index;
    });
}

function getFilteredHistoryEntries() {
  const search = pageContent.querySelector("#history-search").value.trim().toLocaleLowerCase();
  const selectedEvent = pageContent.querySelector("#history-event-filter").value;
  const startDate = pageContent.querySelector("#history-date-from").value;
  const endDate = pageContent.querySelector("#history-date-to").value;

  return getOrderedLogEntries(historyPageData.logs, historyPageData.usersById)
    .filter(entry => {
      if (selectedEvent && entry.log.event !== selectedEvent) {
        return false;
      }

      if ((startDate || endDate) && !entry.timestamp.dateValue) {
        return false;
      }
      if (startDate && entry.timestamp.dateValue < startDate) {
        return false;
      }
      if (endDate && entry.timestamp.dateValue > endDate) {
        return false;
      }

      if (!search) {
        return true;
      }

      const searchableText = [
        entry.log.user_id !== null ? entry.actorLabel : null,
        entry.log.user_id,
        entry.log.event,
        getHistoryEventLabel(entry.log.event)
      ].filter(value => typeof value === "string").join(" ").toLocaleLowerCase();

      return searchableText.includes(search);
    });
}

function renderHistorySummary(entries) {
  const total = pageContent.querySelector("[data-history-total]");
  const eventCounts = pageContent.querySelector("#history-event-counts");
  const resultCount = pageContent.querySelector("[data-history-result-count]");
  const counts = new Map();

  entries.forEach(({ log }) => {
    counts.set(log.event, (counts.get(log.event) ?? 0) + 1);
  });

  total.textContent = String(entries.length);
  total.dataset.state = "success";
  total.setAttribute("aria-busy", "false");
  eventCounts.className = "history-event-counts";
  eventCounts.replaceChildren();

  if (counts.size === 0) {
    const empty = document.createElement("p");
    empty.className = "text-secondary mb-0";
    empty.textContent = "Nenhum evento no conjunto selecionado.";
    eventCounts.append(empty);
  } else {
    counts.forEach((count, event) => {
      const card = document.createElement("article");
      card.className = "summary-card history-event-count";
      const label = document.createElement("span");
      label.className = "summary-card__label";
      label.textContent = getHistoryEventLabel(event);
      const value = document.createElement("strong");
      value.className = "summary-card__value";
      value.textContent = String(count);
      card.append(label, value);
      eventCounts.append(card);
    });
  }

  resultCount.textContent = `${entries.length} ${entries.length === 1 ? "registro" : "registros"}`;
}

function renderHistoryRows() {
  if (historyPageData.logsStatus !== "success") {
    return;
  }

  const tableBody = pageContent.querySelector("#history-table-body");
  const entries = getFilteredHistoryEntries();
  const filtersAreActive = Boolean(
    pageContent.querySelector("#history-search").value.trim() ||
    pageContent.querySelector("#history-event-filter").value ||
    pageContent.querySelector("#history-date-from").value ||
    pageContent.querySelector("#history-date-to").value
  );

  renderHistorySummary(entries);
  tableBody.setAttribute("aria-busy", "false");

  if (entries.length === 0) {
    showHistoryTableMessage(
      historyPageData.logs.length === 0
        ? "Nenhum registro de acesso encontrado."
        : filtersAreActive
          ? "Nenhum registro corresponde aos filtros."
          : "Nenhum registro de acesso encontrado."
    );
    return;
  }

  const rows = entries.map(({ log, timestamp, actorLabel }) => {
    const row = document.createElement("tr");
    if (log.id !== null) {
      row.dataset.logId = log.id;
    }

    const timestampCell = appendAccessCell(row, timestamp.display);
    if (log.timestamp !== null && !timestamp.valid) {
      timestampCell.className = "text-warning";
      timestampCell.title = log.timestamp;
    }

    const eventCell = document.createElement("td");
    const eventBadge = document.createElement("span");
    eventBadge.className = "badge bg-blue-lt history-event-badge";
    eventBadge.textContent = getHistoryEventLabel(log.event);
    eventBadge.title = log.event;
    eventCell.append(eventBadge);
    row.append(eventCell);

    appendAccessCell(row, actorLabel);
    appendAccessCell(
      row,
      log.credential_type === null
        ? "Não informado"
        : credentialTypeLabels.get(log.credential_type) ?? log.credential_type
    );
    appendAccessCell(
      row,
      log.source_ipv4 === null ? "Não informado" : log.source_ipv4
    );

    return row;
  });

  tableBody.replaceChildren(...rows);
}

function setHistoryLoadingState() {
  const total = pageContent.querySelector("[data-history-total]");
  const eventCounts = pageContent.querySelector("#history-event-counts");
  const feedback = pageContent.querySelector("#history-feedback");
  const userFeedback = pageContent.querySelector("#history-user-feedback");
  const tableBody = pageContent.querySelector("#history-table-body");
  const resultCount = pageContent.querySelector("[data-history-result-count]");

  total.textContent = "Carregando...";
  total.dataset.state = "loading";
  total.setAttribute("aria-busy", "true");
  eventCounts.textContent = "Carregando contagens...";
  eventCounts.className = "history-event-counts text-secondary";
  feedback.hidden = true;
  userFeedback.hidden = true;
  resultCount.textContent = "Carregando registros...";
  tableBody.setAttribute("aria-busy", "true");
  showHistoryTableMessage("Carregando histórico...");
  setHistoryFiltersDisabled(true);
}

function showHistoryLoadError(error, unavailable) {
  const total = pageContent.querySelector("[data-history-total]");
  const eventCounts = pageContent.querySelector("#history-event-counts");
  const feedback = pageContent.querySelector("#history-feedback");
  const tableBody = pageContent.querySelector("#history-table-body");
  const resultCount = pageContent.querySelector("[data-history-result-count]");
  const message = error instanceof Error ? error.message : "Erro desconhecido.";
  total.textContent = "Indisponível";
  total.dataset.state = unavailable ? "unavailable" : "error";
  total.setAttribute("aria-busy", "false");
  eventCounts.textContent = "Indisponível";
  eventCounts.className = "history-event-counts text-secondary";
  feedback.classList.toggle("alert-danger", !unavailable);
  feedback.classList.toggle("alert-info", unavailable);
  feedback.textContent = unavailable
    ? logsUnavailableMessage
    : `Não foi possível carregar o histórico. ${message} `;
  if (!unavailable) {
    const retryButton = document.createElement("button");
    retryButton.type = "button";
    retryButton.className = "btn btn-outline-danger btn-sm";
    retryButton.dataset.action = "retry-history-list";
    retryButton.textContent = "Tentar novamente";
    feedback.append(retryButton);
  }
  feedback.hidden = false;
  resultCount.textContent = "Registros indisponíveis";
  tableBody.setAttribute("aria-busy", "false");
  showHistoryTableMessage("O histórico está indisponível.", !unavailable);
  setHistoryFiltersDisabled(true);
}

function showHistoryUserStatus(status, error = null) {
  const feedback = pageContent.querySelector("#history-user-feedback");

  if (status === "loading") {
    feedback.className = "history-user-feedback alert alert-info";
    feedback.textContent = "Resolvendo nomes de usuários...";
    feedback.hidden = false;
  } else if (status === "error") {
    feedback.className = "history-user-feedback alert alert-warning";
    feedback.textContent = `Não foi possível carregar nomes de usuários; os UUIDs serão exibidos.${error instanceof Error ? ` ${error.message}` : ""}`;
    feedback.hidden = false;
  } else {
    feedback.hidden = true;
  }
}

function loadHistoryPage(retry = false) {
  if (retry) {
    logsDataPromise = null;
  }

  const requestId = ++historyPageRequestId;
  historyPageData = {
    ...historyPageData,
    logs: [],
    logsStatus: "loading"
  };
  setHistoryLoadingState();

  getLogsData().then(result => {
    if (requestId !== historyPageRequestId ||
        !pageContent.querySelector("#history-page")) {
      return;
    }

    if (!result.success) {
      historyPageData.logsStatus = result.unavailable ? "unavailable" : "error";
      showHistoryLoadError(result.error, result.unavailable);
      return;
    }

    historyPageData.logs = result.data.logs;
    historyPageData.logsStatus = "success";
    setHistoryFiltersDisabled(false);
    populateHistoryEventFilter();
    pageContent.querySelector("#history-feedback").hidden = true;
    renderHistoryRows();

    if (!historyPageData.logs.some(log => log.user_id !== null && log.user_id !== "system")) {
      historyPageData.usersStatus = "idle";
      return;
    }

    historyPageData.usersStatus = "loading";
    showHistoryUserStatus("loading");
    getUsersData().then(usersResult => {
      if (requestId !== historyPageRequestId ||
          !pageContent.querySelector("#history-page")) {
        return;
      }

      if (!usersResult.success) {
        historyPageData.usersStatus = "error";
        showHistoryUserStatus("error", usersResult.error);
        return;
      }

      historyPageData.usersById = new Map(
        usersResult.data.users.map(user => [user.id, user])
      );
      historyPageData.usersStatus = "success";
      showHistoryUserStatus("success");
      renderHistoryRows();
    });
  });
}

// Seleciona e exibe uma tela
function navigateTo(page) {
  const pages = {
    dashboard: renderDashboard,
    users: renderUsers,
    groups: renderGroups,
    history: renderHistory,
    preferences: renderPreferences
  };

  const renderPage = pages[page];

  if (!renderPage) {
    return;
  }

  pageContent.innerHTML = renderPage();

  if (page === "dashboard") {
    loadDashboardData();
    loadDashboardLogs();
  }

  if (page === "users") {
    loadUsersPage();
  } else if (page === "groups") {
    loadGroupsPage();
  } else if (page === "history") {
    loadHistoryPage();
  } else if (page === "preferences") {
    loadPreferencesPage();
  }

  navigation.querySelectorAll(".nav-link").forEach(link => {
    link.classList.toggle("active", link.dataset.page === page);
  });
}

// Eventos do menu
navigation.addEventListener("click", event => {
  const link = event.target.closest("[data-page]");

  if (!link) {
    return;
  }

  event.preventDefault();
  navigateTo(link.dataset.page);
});

pageContent.addEventListener("click", event => {
  const button = event.target.closest("[data-action]");

  if (!button) {
    return;
  }

  if (button.dataset.action === "show-user-form") {
    showUserForm();
  } else if (button.dataset.action === "edit-user") {
    showUserForm(button.dataset.userId);
  } else if (button.dataset.action === "cancel-user-form") {
    closeUserForm();
  } else if (button.dataset.action === "retry-user-list") {
    loadUsersPage(true);
  } else if (button.dataset.action === "toggle-user-details") {
    const userId = button.dataset.userId;
    if (expandedUserIds.has(userId)) {
      expandedUserIds.delete(userId);
    } else {
      expandedUserIds.add(userId);
    }
    renderFilteredUsers();
  } else if (button.dataset.action === "toggle-group-details") {
    const groupId = button.dataset.groupId;
    if (expandedGroupIds.has(groupId)) {
      expandedGroupIds.delete(groupId);
      renderGroupRows();
    } else {
      expandedGroupIds.add(groupId);
      renderGroupRows();
      const group = groupsPageData.groups.find(item => item.id === groupId);
      if (group &&
          groupHasResolvableChronoReference(group) &&
          groupsPageData.chronoPiesStatus === "idle") {
        loadGroupChronoPies();
      }
    }
  } else if (button.dataset.action === "retry-groups") {
    loadGroupsPage(true);
  } else if (button.dataset.action === "retry-group-chrono") {
    loadGroupChronoPies(true);
  } else if (button.dataset.action === "retry-history-list") {
    loadHistoryPage(true);
  } else if (button.dataset.action === "retry-preferences") {
    loadPreferencesPage(true);
  } else if (button.dataset.action === "show-group-form") {
    openGroupForm();
  } else if (button.dataset.action === "cancel-group-form") {
    closeGroupForm();
  } else if (button.dataset.action === "edit-group") {
    openGroupForm(button.dataset.groupId);
  } else if (button.dataset.action === "remove-group") {
    removeGroup(button.dataset.groupId);
  } else if (button.dataset.action === "remove-user") {
    const user = users.find(item => item.id === button.dataset.userId);

    if (user && window.confirm(`Deseja remover o usuário ${user.name}?`)) {
      removeUser(user.id);
    }
  }
});

pageContent.addEventListener("input", event => {
  if (event.target.id === "user-search") {
    renderFilteredUsers();
  } else if (event.target.id === "history-search") {
    renderHistoryRows();
  }
});

pageContent.addEventListener("change", event => {
  if (event.target.matches(
    "#history-event-filter, #history-date-from, #history-date-to"
  )) {
    renderHistoryRows();
    return;
  }

  if (event.target.matches("#user-status-filter, #user-group-filter")) {
    renderFilteredUsers();
    return;
  }

  const form = event.target.form;

  if (form?.id === "user-form") {
    if (event.target.name.startsWith("permissionOverride-")) {
      const permissionId = event.target.name.slice("permissionOverride-".length);
      synchronizeUserPermissionOverrides(form, permissionId);
    }
    updateEffectivePermissionsPreview(form);
    return;
  }

  if (form?.id !== "group-form") {
    return;
  }

  if (event.target.name === "chronoEnabled" ||
      event.target.name === "permission-register" ||
      event.target.name === "permission-configure") {
    updateGroupFormDependencies(form);
  }
});

pageContent.addEventListener("submit", event => {
  if (event.target.id === "group-form") {
    event.preventDefault();
    const form = event.target;
    const values = getGroupFormValues(form);

    if (!validateGroupForm(form, values)) {
      return;
    }

    const feedbackMessage = saveGroup(values);
    closeGroupForm();
    renderGroupRows();
    showGroupFeedback(feedbackMessage);
    return;
  }

  if (event.target.id !== "user-form") {
    return;
  }

  event.preventDefault();
  const form = event.target;
  const values = getUserFormValues(form);

  if (!validateUserForm(form, values)) {
    return;
  }

  const feedbackMessage = saveUser(values);
  closeUserForm();
  renderUserRows();
  showUserFeedback(feedbackMessage);
});

// Tela inicial
navigateTo("dashboard");
