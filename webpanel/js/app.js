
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

const accesses = [
  { id: "access-1", timestamp: "2026-11-30T14:05:00", userId: "user-1", credentialIdentifier: "NFT-001", credentialType: "NFT", result: "Autorizado" },
  { id: "access-2", timestamp: "2026-11-30T13:42:00", userId: "user-2", credentialIdentifier: "RFID-042", credentialType: "RFID", result: "Autorizado" },
  { id: "access-3", timestamp: "2026-11-30T13:20:00", userId: null, credentialIdentifier: "RFID-UNKNOWN-7", credentialType: "RFID", result: "Negado" },
  { id: "access-4", timestamp: "2026-11-29T18:12:00", userId: "user-3", credentialIdentifier: "NFT-003", credentialType: "NFT", result: "Negado" }
];

function getOrderedAccesses() {
  return [...accesses].sort((first, second) =>
    new Date(second.timestamp) - new Date(first.timestamp)
  );
}

function appendAccessCell(row, value) {
  const cell = document.createElement("td");
  cell.textContent = value;
  row.append(cell);
  return cell;
}

function renderAccessRows(tbody, view = "dashboard") {
  tbody.replaceChildren();
  const orderedAccesses = getOrderedAccesses();

  if (orderedAccesses.length === 0 && view === "history") {
    const row = document.createElement("tr");
    const cell = appendAccessCell(row, "Nenhum registro de acesso encontrado.");
    cell.colSpan = 6;
    cell.className = "text-center text-secondary py-4";
    tbody.append(row);
    return;
  }

  orderedAccesses.forEach(access => {
    const row = document.createElement("tr");
    const user = users.find(item => item.id === access.userId);
    const userLabel = user?.name ?? "Credencial desconhecida";
    const accessDate = new Date(access.timestamp);
    const date = accessDate.toLocaleDateString("pt-BR");
    const time = accessDate.toLocaleTimeString("pt-BR", { hour: "2-digit", minute: "2-digit" });
    const resultCell = (value) => {
      const cell = document.createElement("td");
      const badge = document.createElement("span");
      badge.className = `badge ${access.result === "Autorizado" ? "bg-success-lt" : "bg-danger-lt"}`;
      badge.textContent = value;
      cell.append(badge);
      return cell;
    };

    if (view === "history") {
      appendAccessCell(row, date);
      appendAccessCell(row, time);
      appendAccessCell(row, userLabel);
      appendAccessCell(row, access.credentialIdentifier ?? "—");
      appendAccessCell(row, access.credentialType ?? "—");
      row.append(resultCell(access.result));
    } else {
      appendAccessCell(row, userLabel);
      appendAccessCell(row, time);
      appendAccessCell(row, access.credentialType ?? "—");
      row.append(resultCell(access.result));
    }

    tbody.append(row);
  });
}

// Tela Dashboard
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
            <div class="h1 mb-0 text-success">Destrancada</div>
          </div>
        </div>
      </div>

      <div class="col-sm-6 col-xl-4">
        <div class="card">
          <div class="card-body">
            <div class="subheader">Usuários cadastrados</div>
            <div class="h1 mb-0">${users.length}</div>
          </div>
        </div>
      </div>

      <div class="col-sm-6 col-xl-4">
        <div class="card">
          <div class="card-body">
            <div class="subheader">Acessos registrados hoje</div>
            <div class="h1 mb-0">28</div>
          </div>
        </div>
      </div>

      <div class="col-12">
        <div class="card">
          <div class="card-header">
            <h3 class="card-title">Acessos recentes</h3>
          </div>

          <div class="table-responsive">
            <table class="table table-vcenter card-table">
              <thead>
                <tr>
                  <th>Usuário</th>
                  <th>Horário</th>
                  <th>Método</th>
                  <th>Resultado</th>
                </tr>
              </thead>
              <tbody data-access-table="dashboard"></tbody>
            </table>
          </div>
        </div>
      </div>

    </div>
  `;
}

// Tela de usuários
function renderUsers() {
  const credentialTypeOptions = CREDENTIAL_TYPES
    .map(type => `<option value="${type}">${type}</option>`)
    .join("");
  const permissionOverrideOptions = PERMISSION_OVERRIDE_OPTIONS
    .map(option => `<option value="${option.value}">${option.label}</option>`)
    .join("");
  const permissionOverrideFields = GROUP_PERMISSIONS.map(permission => `
    <div class="col-12 col-md-6">
      <label class="form-label" for="user-permission-${permission.id}">${permission.label}</label>
      <select class="form-select" id="user-permission-${permission.id}" name="permissionOverride-${permission.id}" required aria-describedby="user-permission-${permission.id}-error">
        ${permissionOverrideOptions}
      </select>
      <div class="invalid-feedback" id="user-permission-${permission.id}-error"></div>
    </div>
  `).join("");

  return `
    <div class="page-heading">
      <h2 class="page-title">Usuários e chaves</h2>
      <div class="text-secondary">
        Gerencie as pessoas e suas credenciais
      </div>
    </div>

    <div id="user-feedback" class="alert alert-success" role="status" aria-live="polite" hidden></div>

    <div class="card">
      <div class="card-header d-flex flex-wrap gap-2 justify-content-between">
        <h3 class="card-title">Usuários cadastrados</h3>
        <button class="btn btn-primary" type="button" data-action="show-user-form" aria-expanded="false">
          Novo usuário
        </button>
      </div>

      <div class="card-body border-bottom" data-user-form-container hidden>
        <h4 id="user-form-title" class="mb-3">Novo usuário</h4>
        <form id="user-form" novalidate>
          <div class="row g-3">
            <div class="col-12 col-md-6">
              <label class="form-label" for="user-name">Nome completo</label>
              <input class="form-control" id="user-name" name="name" type="text" autocomplete="name" required aria-describedby="user-name-error">
              <div class="invalid-feedback" id="user-name-error"></div>
            </div>
            <div class="col-12 col-md-6">
              <label class="form-label" for="user-group">Grupo</label>
              <select class="form-select" id="user-group" name="groupId" required aria-describedby="user-group-error">
                <option value="">Selecione um grupo</option>
              </select>
              <div class="invalid-feedback" id="user-group-error"></div>
            </div>
            <div class="col-12 col-md-6">
              <label class="form-label" for="credential-type">Tipo de credencial</label>
              <select class="form-select" id="credential-type" name="credentialType" required aria-describedby="credential-type-error">
                <option value="">Selecione um tipo</option>
                ${credentialTypeOptions}
              </select>
              <div class="invalid-feedback" id="credential-type-error"></div>
            </div>
            <div class="col-12 col-md-6">
              <label class="form-label" for="credential-identifier">Identificador da credencial</label>
              <input class="form-control" id="credential-identifier" name="credentialIdentifier" type="text" required aria-describedby="credential-identifier-error">
              <div class="invalid-feedback" id="credential-identifier-error"></div>
            </div>
          </div>

          <fieldset class="mt-4">
            <legend class="form-label">Permissões individuais</legend>
            <p class="form-hint">
              Herde as permissões do grupo ou defina uma exceção para este usuário. As alterações não modificam outros usuários do grupo.
            </p>
            <div class="row g-3">${permissionOverrideFields}</div>
          </fieldset>

          <section class="mt-4" aria-labelledby="effective-permissions-title" aria-live="polite">
            <h5 id="effective-permissions-title">Permissões efetivas</h5>
            <p class="form-hint" data-effective-permissions-summary>
              Selecione um grupo para visualizar as permissões efetivas.
            </p>
            <ul class="list-group" id="effective-permissions-list"></ul>
          </section>

          <div class="mt-3 d-flex flex-wrap gap-2">
            <button class="btn btn-primary" type="submit" data-user-submit>Cadastrar usuário</button>
            <button class="btn btn-outline-secondary" type="button" data-action="cancel-user-form">Cancelar</button>
          </div>
        </form>
      </div>

      <div class="table-responsive">
        <table class="table table-vcenter card-table">
          <thead>
            <tr>
              <th>Nome</th>
              <th>Grupo</th>
              <th>Tipo de credencial</th>
              <th>Identificador</th>
              <th>Estado</th>
              <th><span class="visually-hidden">Ações</span></th>
            </tr>
          </thead>
          <tbody id="user-table-body"></tbody>
        </table>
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
  const permissionInputs = GROUP_PERMISSIONS.map(permission => `
    <div class="col-12 col-sm-6">
      <label class="form-check">
        <input class="form-check-input" id="group-permission-${permission.id}" name="permission-${permission.id}" type="checkbox">
        <span class="form-check-label">${permission.label}</span>
      </label>
    </div>
  `).join("");

  return `
    <div class="page-heading">
      <h2 class="page-title">Grupos e permissões</h2>
      <div class="text-secondary">
        Gerencie grupos, permissões padrão e janela de acesso
      </div>
    </div>

    <div id="group-feedback" class="alert" role="status" aria-live="polite" hidden></div>

    <div class="card">
      <div class="card-header d-flex flex-wrap gap-2 justify-content-between">
        <h3 class="card-title">Grupos cadastrados</h3>
        <button class="btn btn-primary" type="button" data-action="show-group-form" aria-expanded="false">
          Novo grupo
        </button>
      </div>

      <div class="card-body border-bottom" data-group-form-container hidden>
        <h4 id="group-form-title" class="mb-3">Novo grupo</h4>
        <form id="group-form" novalidate>
          <div class="mb-3">
            <label class="form-label" for="group-name">Nome do grupo</label>
            <input class="form-control" id="group-name" name="name" type="text" required aria-describedby="group-name-error">
            <div class="invalid-feedback" id="group-name-error"></div>
          </div>

          <fieldset class="mb-3" aria-describedby="group-permissions-help group-permissions-error">
            <legend class="form-label">Permissões padrão</legend>
            <div class="row g-2">${permissionInputs}</div>
            <div class="form-hint" id="group-permissions-help">
              Cadastrar exige Configurar. Ativar Cadastrar também ativa Configurar; Configurar não pode ser desativada enquanto Cadastrar estiver ativo.
            </div>
            <div class="invalid-feedback" id="group-permissions-error"></div>
          </fieldset>

          <div class="mb-3">
            <label class="form-check">
              <input class="form-check-input" id="group-chrono-enabled" name="chronoEnabled" type="checkbox">
              <span class="form-check-label">Ativar Chrono Allow</span>
            </label>
          </div>

          <div class="row g-3 mb-3" data-chrono-fields hidden>
            <div class="col-12 col-sm-6">
              <label class="form-label" for="group-start-time">Horário inicial</label>
              <input class="form-control" id="group-start-time" name="startTime" type="time" step="60" aria-describedby="group-start-time-error">
              <div class="invalid-feedback" id="group-start-time-error"></div>
            </div>
            <div class="col-12 col-sm-6">
              <label class="form-label" for="group-end-time">Horário final</label>
              <input class="form-control" id="group-end-time" name="endTime" type="time" step="60" aria-describedby="group-end-time-error">
              <div class="invalid-feedback" id="group-end-time-error"></div>
            </div>
          </div>
          <p class="form-hint">
            O início é inclusivo e o término exclusivo; o intervalo pode atravessar a meia-noite. O Chrono Allow não bloqueia a saída pelo lado interno; a aplicação efetiva cabe ao firmware.
          </p>

          <div class="d-flex flex-wrap gap-2">
            <button class="btn btn-primary" type="submit" data-group-submit>Cadastrar grupo</button>
            <button class="btn btn-outline-secondary" type="button" data-action="cancel-group-form">Cancelar</button>
          </div>
        </form>
      </div>

      <div class="table-responsive">
        <table class="table table-vcenter card-table">
          <thead>
            <tr>
              <th>Nome do grupo</th>
              <th>Permissões padrão</th>
              <th>Chrono Allow</th>
              <th>Horário</th>
              <th><span class="visually-hidden">Ações</span></th>
            </tr>
          </thead>
          <tbody id="group-table-body"></tbody>
        </table>
      </div>
    </div>
  `;
}

function renderGroupRows() {
  const tableBody = pageContent.querySelector("#group-table-body");
  tableBody.replaceChildren();

  if (groups.length === 0) {
    const row = document.createElement("tr");
    const cell = document.createElement("td");
    cell.colSpan = 5;
    cell.textContent = "Nenhum grupo cadastrado.";
    row.append(cell);
    tableBody.append(row);
    return;
  }

  groups.forEach(group => {
    const row = document.createElement("tr");
    const nameCell = document.createElement("td");
    const permissionsCell = document.createElement("td");
    const chronoCell = document.createElement("td");
    const scheduleCell = document.createElement("td");
    const actionsCell = document.createElement("td");
    const editButton = document.createElement("button");
    const deleteButton = document.createElement("button");
    const permissionLabels = GROUP_PERMISSIONS
      .filter(permission => group.permissions.includes(permission.id))
      .map(permission => permission.label);

    nameCell.textContent = group.name;
    permissionsCell.textContent = permissionLabels.length
      ? permissionLabels.join(", ")
      : "Nenhuma";
    chronoCell.textContent = group.chronoAllow.enabled ? "Ativado" : "Desativado";
    scheduleCell.textContent = group.chronoAllow.enabled
      ? `${group.chronoAllow.start}–${group.chronoAllow.end}`
      : "—";

    editButton.className = "btn btn-outline-primary btn-sm me-2";
    editButton.type = "button";
    editButton.textContent = "Editar";
    editButton.dataset.action = "edit-group";
    editButton.dataset.groupId = group.id;
    editButton.setAttribute("aria-label", `Editar grupo ${group.name}`);

    deleteButton.className = "btn btn-outline-danger btn-sm";
    deleteButton.type = "button";
    deleteButton.textContent = "Excluir";
    deleteButton.dataset.action = "remove-group";
    deleteButton.dataset.groupId = group.id;
    deleteButton.setAttribute("aria-label", `Excluir grupo ${group.name}`);

    actionsCell.append(editButton, deleteButton);
    row.append(nameCell, permissionsCell, chronoCell, scheduleCell, actionsCell);
    tableBody.append(row);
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

// Tela de histórico
function renderHistory() {
  return `
    <div class="page-heading">
      <h2 class="page-title">Histórico de acessos</h2>
      <div class="text-secondary">
        Consulte as tentativas de acesso registradas
      </div>
    </div>

    <div class="card">
      <div class="card-header">
        <h3 class="card-title">Registros recentes</h3>
      </div>

      <div class="table-responsive">
        <table class="table table-vcenter card-table">
          <thead>
            <tr>
              <th>Data</th>
              <th>Horário</th>
              <th>Usuário</th>
              <th>Identificador da credencial</th>
              <th>Tipo de credencial</th>
              <th>Resultado</th>
            </tr>
          </thead>
          <tbody data-access-table="history"></tbody>
        </table>
      </div>
    </div>
  `;
}

// Seleciona e exibe uma tela
function navigateTo(page) {
  const pages = {
    dashboard: renderDashboard,
    users: renderUsers,
    groups: renderGroups,
    history: renderHistory
  };

  const renderPage = pages[page];

  if (!renderPage) {
    return;
  }

  pageContent.innerHTML = renderPage();

  const accessTable = pageContent.querySelector("[data-access-table]");
  if (accessTable) {
    renderAccessRows(accessTable, accessTable.dataset.accessTable);
  }

  if (page === "users") {
    populateUserGroupOptions();
    renderUserRows();
  } else if (page === "groups") {
    renderGroupRows();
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

pageContent.addEventListener("change", event => {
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
