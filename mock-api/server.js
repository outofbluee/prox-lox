"use strict";

const http = require("node:http");

const users = [
  {
    id: "550e8400-e29b-41d4-a716-446655440001",
    name: "João Silva",
    status: "active",
    groups: [
      {
        group_id: "660e8400-e29b-41d4-a716-446655440001",
        role: "member",
        permission_overrides: { grant: [], deny: [] },
        chrono_pie: null
      }
    ],
    credentials: [
      {
        id: "550e8400-e29b-41d4-a716-446655440201",
        type: "rfid",
        identifier: "04:A1:B2:C3:D4:E5",
        status: "active",
        expires_at: null
      }
    ]
  },
  {
    id: "550e8400-e29b-41d4-a716-446655440002",
    name: "Maria Oliveira",
    status: "active",
    groups: [
      {
        group_id: "660e8400-e29b-41d4-a716-446655440002",
        role: "manager",
        permission_overrides: { grant: [], deny: [] },
        chrono_pie: null
      }
    ],
    credentials: [
      {
        id: "550e8400-e29b-41d4-a716-446655440202",
        type: "rfid",
        identifier: "04:F6:E7:D8:C9:B0",
        status: "active",
        expires_at: null
      },
      {
        id: "550e8400-e29b-41d4-a716-446655440203",
        type: "nft",
        identifier: "nft:proxlox:8f3a2c1d",
        status: "active",
        expires_at: null
      }
    ]
  },
  {
    id: "550e8400-e29b-41d4-a716-446655440003",
    name: "Carlos Souza",
    status: "suspended",
    groups: [],
    credentials: [
      {
        id: "550e8400-e29b-41d4-a716-446655440204",
        type: "rfid",
        identifier: "04:12:34:56:78:9A",
        status: "revoked",
        expires_at: null
      }
    ]
  }
];

const groups = [
  {
    id: "660e8400-e29b-41d4-a716-446655440001",
    name: "Laboratory",
    rank: 2,
    chrono_pie: "laboratory_default",
    roles: {
      manager: {
        rank: 0,
        chrono_pie: "default",
        permissions: ["open", "lock", "configure", "register"]
      },
      member: { rank: 2, chrono_pie: "default", permissions: ["open"] }
    }
  },
  {
    id: "660e8400-e29b-41d4-a716-446655440002",
    name: "Gaming",
    rank: 3,
    chrono_pie: "gaming_default",
    roles: {
      manager: {
        rank: 0,
        chrono_pie: "default",
        permissions: ["open", "lock", "configure"]
      },
      member: { rank: 2, chrono_pie: "default", permissions: ["open"] }
    }
  },
  {
    id: "660e8400-e29b-41d4-a716-446655440003",
    name: "Administration",
    rank: 0,
    chrono_pie: "administration_default",
    roles: {
      manager: {
        rank: 0,
        chrono_pie: "default",
        permissions: ["open", "lock", "configure", "register"]
      },
      member: { rank: 2, chrono_pie: "default", permissions: ["open", "lock"] }
    }
  }
];

const chronoPies = [
  {
    id: "laboratory_default",
    timezone: "America/Sao_Paulo",
    periods: [
      {
        id: "weekday",
        days: ["monday", "tuesday", "wednesday", "thursday", "friday"],
        start: "08:00",
        end: "18:00",
        permissions: ["open"]
      }
    ]
  },
  {
    id: "gaming_default",
    timezone: "America/Sao_Paulo",
    periods: [
      {
        id: "daily",
        days: ["monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday"],
        start: "10:00",
        end: "22:00",
        permissions: ["open"]
      }
    ]
  },
  {
    id: "administration_default",
    timezone: "America/Sao_Paulo",
    periods: [
      {
        id: "daily",
        days: ["monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday"],
        start: "07:00",
        end: "23:00",
        permissions: ["open", "lock"]
      }
    ]
  }
];

const preferences = {
  s_web_connection: true,
  network_ssid: "ProxLox-Network",
  network_password_configured: true,
  current_mode: "lock_mode"
};

const logs = [
  {
    id: "log-001",
    timestamp: "2026-12-10T13:45:00-03:00",
    event: "door_open",
    user_id: "550e8400-e29b-41d4-a716-446655440001",
    credential_type: "rfid",
    source_ipv4: null
  },
  {
    id: "log-002",
    timestamp: "2026-12-10T14:00:00-03:00",
    event: "api_action",
    user_id: "550e8400-e29b-41d4-a716-446655440001",
    credential_type: null,
    source_ipv4: "192.168.1.105"
  },
  {
    id: "log-003",
    timestamp: "2026-12-10T14:15:00-03:00",
    event: "door_lock",
    user_id: "550e8400-e29b-41d4-a716-446655440002",
    credential_type: "nft",
    source_ipv4: null
  },
  {
    id: "log-004",
    timestamp: "2026-12-10T14:30:00-03:00",
    event: "config_access",
    user_id: null,
    credential_type: null,
    source_ipv4: "192.168.1.105"
  }
];

const endpoints = new Map([
  ["/api/device/status", {
    success: true,
    data: { device: "Prox-Lox", status: "online" }
  }],
  ["/api/users", { success: true, data: { users }, error: null }],
  ["/api/groups", { success: true, data: { groups }, error: null }],
  ["/api/chrono-pies", { success: true, data: { chrono_pies: chronoPies }, error: null }],
  ["/api/preferences", { success: true, data: { preferences }, error: null }],
  ["/api/logs", { success: true, data: { logs }, error: null }]
]);

function isLocalOrigin(origin) {
  return origin === "null" || /^http:\/\/(localhost|127\.0\.0\.1)(:\d+)?$/.test(origin);
}

function sendJson(response, statusCode, body) {
  response.writeHead(statusCode, {
    "Content-Type": "application/json; charset=utf-8",
    "X-Content-Type-Options": "nosniff"
  });
  response.end(JSON.stringify(body));
}

const server = http.createServer((request, response) => {
  const origin = request.headers.origin;
  response.setHeader("Vary", "Origin");

  if (typeof origin === "string" && isLocalOrigin(origin)) {
    response.setHeader("Access-Control-Allow-Origin", origin);
  }

  const url = new URL(request.url, "http://localhost");

  if (request.method === "OPTIONS") {
    response.setHeader("Access-Control-Allow-Methods", "GET, OPTIONS");
    response.setHeader("Access-Control-Allow-Headers", "Content-Type");
    response.writeHead(204, {
      "Content-Type": "application/json; charset=utf-8"
    });
    response.end();
    return;
  }

  const data = endpoints.get(url.pathname);
  if (data === undefined) {
    sendJson(response, 404, {
      success: false,
      data: null,
      error: { code: "NOT_FOUND", message: "Route not found" }
    });
    return;
  }

  if (request.method !== "GET") {
    sendJson(response, 405, {
      success: false,
      data: null,
      error: { code: "METHOD_NOT_ALLOWED", message: "Method not allowed" }
    });
    return;
  }

  sendJson(response, 200, data);
});

server.on("error", error => {
  console.error("Mock API server error:", error);
  process.exitCode = 1;
});

server.listen(3001, "localhost", () => {
  console.log("Prox-Lox mock API listening at http://localhost:3001");
});
