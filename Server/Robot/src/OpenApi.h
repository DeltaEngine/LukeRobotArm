#pragma once
static const char openApiJSON[] = R"OPENAPI({
  "openapi": "3.0.3",
  "info": {
    "version": "5.0.0",
    "title": "Luke Robot API",
		"description": "Everybody may read and everybody may `/stop`. Only one client at a time can change something: `/connect` gives it a token for the header `Authorization: Bearer <token>`, without it such a call is answered with 401. On this page press Authorize and enter the token.\n\n- `/connect`, `/disconnect`: begin and end the control of the robot.\n- `/status`: robot readiness, IP address, Vision IP for camera stream, available motors, errors, and last LED color.\n- `/position`: current XYZ position, named joint angles, gripper opening, last motion time, active command and pending motions.\n- `/move`: one motion with ordered trajectory, grip, cartesian or joint commands, from simple actions to complete pick-and-place tasks.\n- `/color`: LED color or animation. Examples for every command and LED mode appear below.\n- `/parameters`: read all geometry and motion parameters, or persist validated partial updates while idle.\n- `/identify_gripper`: detect attached gripper type.\n- `/calibrate_gripper`: start gripper calibration."
  },
  "paths": {
    "/.well-known/luke": {
      "get": {
        "tags": [
          "methods"
        ],
        "summary": "Which robot this is and which firmware it runs",
        "responses": {
          "200": {
            "description": "`version` is the version of this answer, `api` the version of this description, `build` names the exact firmware.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "required": ["type", "version", "id", "host", "ip", "ready", "api", "build"],
                  "properties": {
                    "type": { "type": "string", "enum": ["luke-robot"] },
                    "version": { "type": "integer", "enum": [1] },
                    "id": { "type": "string", "example": "Luke-A1B2C3" },
                    "host": { "type": "string", "example": "Luke-A1B2C3.local" },
                    "ip": { "type": "string" },
                    "ready": { "type": "boolean", "description": "True when the robot has found its positions." },
                    "api": { "type": "string", "example": "5.0.0" },
                    "build": { "type": "string", "example": "0123abcd" }
                  }
                }
              }
            }
          }
        }
      }
    },
    "/status": {
      "get": {
        "responses": {
          "200": {
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "additionalProperties": false,
                  "required": [
                    "status",
                    "ip",
                    "servo_motors",
                    "dc_motor",
                    "vision_ip",
                    "errors",
                    "color",
                    "stopped",
                    "connected",
                    "connected_seconds",
                    "yours"
                  ],
                  "properties": {
                    "connected": { "type": "boolean", "description": "Somebody controls the robot." },
                    "connected_seconds": { "type": "integer", "description": "Since when, 0 when nobody is connected." },
                    "yours": { "type": "boolean", "description": "True when this call came with the valid token." },
                    "errors": {
                      "items": {
                        "type": "string"
                      },
                      "type": "array"
                    },
                    "status": {
                      "type": "string",
                      "enum": [
                        "Ready",
                        "Failed",
                        "Initializing"
                      ],
                      "description": "Any error means Failed. Initializing includes homing, calibration, and active Vision discovery."
                    },
                    "stopped": {
                      "type": "boolean",
                      "description": "True after /stop until /release. Nothing moves in this state."
                    },
                    "release_needed": {
                      "type": "boolean",
                      "description": "True when only /release helps: after a stop, after a restart that needs a look at the robot, and after the column stalled. errors says what happens then."
                    },
                    "dc_motor": {
                      "type": "boolean",
                      "description": "True when the column motor driver is available."
                    },
                    "vision_ip": {
                      "type": "string",
                      "nullable": true,
                      "description": "null when no Vision is connected",
                      "format": "ipv4"
                    },
                    "servo_motors": {
                      "type": "integer",
                      "maximum": 6,
                      "minimum": 0
                    },
                    "ip": {
                      "format": "ipv4",
                      "type": "string"
                    },
                    "color": {
                      "type": "object",
                      "required": [
                        "r",
                        "g",
                        "b",
                        "mode"
                      ],
                      "properties": {
                        "g": {
                          "type": "integer",
                          "maximum": 255,
                          "minimum": 0
                        },
                        "mode": {
                          "type": "string",
                          "default": "solid",
                          "enum": [
                            "solid",
                            "blink",
                            "white_swap",
                            "rgb_slow",
                            "rgb_fast",
                            "rgbw_slow",
                            "rgbw_fast"
                          ],
                          "description": "solid: fixed RGB; blink: alternate RGB/off every 500 ms; white_swap: alternate RGB/white every 500 ms; rgb_slow/rgb_fast: red, green, blue cycle every 500/250 ms; rgbw_slow/rgbw_fast: same cycle including white. RGB 0,0,0 turns strip off. Mode alone starts with white."
                        },
                        "b": {
                          "type": "integer",
                          "maximum": 255,
                          "minimum": 0
                        },
                        "r": {
                          "type": "integer",
                          "maximum": 255,
                          "minimum": 0
                        }
                      }
                    }
                  }
                },
                "example": {
                  "stopped": false,
                  "connected": false,
                  "connected_seconds": 0,
                  "yours": false,
                  "errors": [],
                  "status": "Ready",
                  "dc_motor": 1,
                  "vision_ip": "192.0.2.3",
                  "servo_motors": 3,
                  "ip": "192.0.2.2"
                }
              }
            },
            "description": "Status retrieved (Ready, Failed, or Initializing)"
          }
        },
        "summary": "Get robot overview, camera address and LED color",
        "description": "Read robot readiness, IP, vision_ip for the camera stream, available motors, errors and the last configured LED RGB color and animation. Color includes changes made internally by the robot.",
        "tags": [
          "methods"
        ]
      }
    },
    "/position": {
      "get": {
        "summary": "Get current robot position and motion progress",
        "responses": {
          "200": {
            "description": "Current robot position, joint angles and motion progress",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "required": [
                    "cartesian_mm",
                    "column_height_mm",
                    "motors",
                    "last_motion_ms",
                    "current_motion",
                    "pending_motions"
                  ],
                  "properties": {
                    "cartesian_mm": {
                      "type": "object",
                      "description": "End effector XYZ in millimeters. Each axis is 0 until a pose is measured.",
                      "properties": {
                        "x": {
                          "type": "number"
                        },
                        "y": {
                          "type": "number"
                        },
                        "z": {
                          "type": "number"
                        }
                      }
                    },
                    "motors": {
                      "type": "array",
                      "items": {
                        "type": "object",
                        "required": [
                          "name"
                        ],
                        "properties": {
                          "name": {
                            "type": "string",
                            "enum": [
                              "Base",
                              "Arm",
                              "Wrist roll",
                              "Wrist pitch",
                              "Wrist yaw",
                              "Gripper"
                            ]
                          },
                          "angle": {
                            "type": "number",
                            "description": "Joint angle in degrees. 0 until a reading is available."
                          },
                          "percent": {
                            "type": "number",
                            "minimum": 0,
                            "maximum": 100,
                            "description": "Gripper opening: 0 = closed, 100 = open. 0 until a reading is available."
                          }
                        }
                      }
                    },
                    "last_motion_ms": {
                      "type": "integer",
                      "minimum": 0,
                      "description": "Last accepted motion time in milliseconds since robot startup. 0 before the first motion. Remains after completion."
                    },
                    "current_motion": {
                      "type": "object",
                      "nullable": true,
                      "allOf": [
                        {
                          "$ref": "#/components/schemas/CurrentMotion"
                        }
                      ]
                    },
                    "pending_motions": {
                      "type": "array",
                      "items": {
                        "$ref": "#/components/schemas/PendingMotion"
                      }
                    },
                    "column_height_mm": {
                      "type": "number",
                      "description": "Measured column travel in millimeters from the lower homed stop. 0 until position is measured. Separate from end effector z."
                    }
                  }
                },
                "example": {
                  "cartesian_mm": {
                    "x": 250,
                    "y": 150,
                    "z": 80
                  },
                  "motors": [
                    {
                      "name": "Base",
                      "angle": 30
                    },
                    {
                      "name": "Arm",
                      "angle": 45
                    },
                    {
                      "name": "Gripper",
                      "percent": 40
                    }
                  ],
                  "last_motion_ms": 120500,
                  "current_motion": {
                    "description": "Grab trash and throw away",
                    "command": {
                      "type": "trajectory",
                      "x": 300,
                      "y": 200,
                      "z": 10,
                      "clearance_z": 80,
                      "speedPercentage": 65
                    },
                    "remaining_commands": [
                      {
                        "type": "grip",
                        "percent": 10,
                        "torque": 45,
                        "speedPercentage": 65
                      },
                      {
                        "type": "trajectory",
                        "x": -200,
                        "y": 100,
                        "z": 20,
                        "clearance_z": 100,
                        "speedPercentage": 65
                      },
                      {
                        "type": "grip",
                        "percent": 50,
                        "torque": 45,
                        "speedPercentage": 65
                      }
                    ]
                  },
                  "pending_motions": [
                    {
                      "description": "Open gripper",
                      "last_motion_ms": 120500,
                      "commands": [
                        {
                          "type": "grip",
                          "percent": 100,
                          "torque": 45,
                          "speedPercentage": 65
                        }
                      ]
                    }
                  ],
                  "column_height_mm": 185
                }
              }
            }
          }
        },
        "description": "Current position and motion progress.\n\n- `cartesian_mm`: end effector XYZ in millimeters. Each axis is 0 until a pose is measured.\n- `motors`: connected joints. `angle` is degrees. Gripper uses `percent` (0 closed, 100 open). Unknown readings are 0. Motors that are not connected are left out.\n- `column_height_mm`: column travel in millimeters above the lower homed stop. Separate from end effector z. 0 until measured.\n- `current_motion`: the active command and commands still to run. Null when the robot is idle.\n- `pending_motions`: motions waiting to run. Empty when nothing is queued.\n- `last_motion_ms`: when the last motion was submitted, in milliseconds since startup. Stays after the motion finishes. 0 before the first motion.\n\nA failed motion stays in `current_motion` with state Failed. Queued work pauses until you resume or replace it.",
        "tags": [
          "methods"
        ]
      }
    },
    "/move": {
      "post": {
        "security": [{ "token": [] }],
        "summary": "Issue one motion with ordered commands",
        "requestBody": {
          "required": true,
          "content": {
            "application/json": {
              "schema": {
                "type": "object",
                "additionalProperties": false,
                "properties": {
                  "description": {
                    "type": "string",
                    "maxLength": 96
                  },
                  "mode": {
                    "type": "string",
                    "enum": [
                      "queue",
                      "replace",
                      "wait",
                      "resume"
                    ],
                    "description": "queue appends; replace cancels existing work; resume retries a failed motion without new commands. HTTP wait queues without blocking.",
                    "default": "queue"
                  },
                  "commands": {
                    "type": "array",
                    "minItems": 1,
                    "maxItems": 16,
                    "items": {
                      "$ref": "#/components/schemas/Command"
                    }
                  }
                },
                "oneOf": [
                  {
                    "required": [
                      "commands"
                    ],
                    "properties": {
                      "mode": {
                        "enum": [
                          "queue",
                          "replace",
                          "wait"
                        ]
                      }
                    }
                  },
                  {
                    "required": [
                      "mode"
                    ],
                    "properties": {
                      "mode": {
                        "enum": [
                          "resume"
                        ]
                      }
                    },
                    "not": {
                      "required": [
                        "commands"
                      ]
                    }
                  }
                ]
              },
              "example": {
                "description": "grab trash and throw away",
                "mode": "queue",
                "commands": [
                  {
                    "type": "grip",
                    "percent": 40
                  },
                  {
                    "type": "trajectory",
                    "x": 300,
                    "y": 200,
                    "z": 10,
                    "clearance_z": 80
                  },
                  {
                    "type": "grip",
                    "percent": 10
                  },
                  {
                    "type": "trajectory",
                    "x": -200,
                    "y": 100,
                    "z": 20,
                    "clearance_z": 100
                  },
                  {
                    "type": "grip",
                    "percent": 50
                  }
                ]
              }
            }
          }
        },
        "responses": {
          "200": {
            "description": "Motion is queued. `motions` is how many motions are on the robot now, including this one.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "additionalProperties": false,
                  "required": [
                    "motions",
                    "description"
                  ],
                  "properties": {
                    "motions": {
                      "type": "integer",
                      "minimum": 0,
                      "maximum": 16,
                      "description": "Motions currently on the robot, including the one running."
                    },
                    "description": {
                      "type": "string",
                      "maxLength": 96,
                      "description": "Description of the motion just queued, or of the motion resumed."
                    }
                  }
                },
                "example": {
                  "motions": 1,
                  "description": "grab trash and throw away"
                }
              }
            }
          },
          "400": {
            "description": "Invalid command, missing motor, uncalibrated motor, or unreachable position; error contains details"
          },
          "409": {
            "description": "Queue full or previous motion failed; error contains details"
          }
        },
        "description": "Submit one motion containing ordered commands. Use one command for a simple action, or combine several for a complete task.\n\n| Command | What it does | Quick example |\n|---|---|---|\n| trajectory | Lift to clearance_z, travel to XYZ, then lower to target height. A hand that is already higher travels at its height. The higher the hand, the shorter the reach: on the way a stretched arm is drawn in as far as the height needs. | `{\"type\":\"trajectory\",\"x\":300,\"y\":200,\"z\":10,\"clearance_z\":80}` |\n| grip | Open or close gripper by percentage. 0 = closed, 100 = open. | `{\"type\":\"grip\",\"percent\":40,\"torque\":45}` |\n| cartesian | Move end effector to XYZ in millimeters; command type is `move`. | `{\"type\":\"move\",\"x\":300,\"y\":200,\"z\":100}` |\n| joints | Set selected joint angles in degrees and optional column travel p in millimeters. | `{\"type\":\"joints\",\"j1\":30,\"j2\":45,\"p\":100}` |\n\n`queue` appends the motion; `replace` interrupts current work and starts a new motion. On failure the robot stops, blinks red, keeps the failed motion and pauses pending motions. Errors appear in `/status`. After correcting the problem, send `{\"mode\":\"resume\"}` to retry the failed command and continue remaining work. HTTP calls return immediately; use `/position` to follow execution. Coordinates must fit your robot's calibrated workspace.",
        "tags": [
          "methods"
        ]
      }
    },
    "/color": {
      "post": {
        "security": [{ "token": [] }],
        "responses": {
          "200": {
            "description": "Color command issued. The response body is empty. The robot does not report whether the LEDs changed. A robot fault keeps the blinking red indicator, so the new color is not applied until that fault is cleared."
          }
        },
        "summary": "Set LED color or animation",
        "requestBody": {
          "required": true,
          "content": {
            "application/json": {
              "schema": {
                "type": "object",
                "additionalProperties": false,
                "properties": {
                  "g": {
                    "type": "integer",
                    "maximum": 255,
                    "minimum": 0
                  },
                  "mode": {
                    "type": "string",
                    "default": "solid",
                    "enum": [
                      "solid",
                      "blink",
                      "white_swap",
                      "rgb_slow",
                      "rgb_fast",
                      "rgbw_slow",
                      "rgbw_fast"
                    ],
                    "description": "solid: fixed RGB; blink: alternate RGB/off every 500 ms; white_swap: alternate RGB/white every 500 ms; rgb_slow/rgb_fast: red, green, blue cycle every 500/250 ms; rgbw_slow/rgbw_fast: same cycle including white. RGB 0,0,0 turns strip off. Mode alone starts with white."
                  },
                  "b": {
                    "type": "integer",
                    "maximum": 255,
                    "minimum": 0
                  },
                  "r": {
                    "type": "integer",
                    "maximum": 255,
                    "minimum": 0
                  }
                },
                "anyOf": [
                  {
                    "required": [
                      "r",
                      "g",
                      "b"
                    ]
                  },
                  {
                    "required": [
                      "mode"
                    ]
                  }
                ]
              },
              "example": {
                "g": 100,
                "mode": "solid",
                "b": 0,
                "r": 255
              }
            }
          }
        },
        "description": "Set RGB components from 0 to 255. Default mode is `solid`. RGB 0,0,0 turns strip off. An animation can be selected without RGB values.\n\n| Mode | Behavior | Example |\n|---|---|---|\n| solid | Fixed color. | `{\"r\":0,\"g\":0,\"b\":255}` |\n| blink | Alternate color and off every 500 ms. | `{\"r\":0,\"g\":0,\"b\":255,\"mode\":\"blink\"}` |\n| white_swap | Alternate selected color and white every 500 ms. | `{\"r\":0,\"g\":255,\"b\":0,\"mode\":\"white_swap\"}` |\n| rgb_slow | Cycle red, green, blue every 500 ms. | `{\"mode\":\"rgb_slow\"}` |\n| rgb_fast | Cycle red, green, blue every 250 ms. | `{\"mode\":\"rgb_fast\"}` |\n| rgbw_slow | Cycle red, green, blue, white every 500 ms. | `{\"mode\":\"rgbw_slow\"}` |\n| rgbw_fast | Cycle red, green, blue, white every 250 ms. | `{\"mode\":\"rgbw_fast\"}` |\n\nRobot indicators: blinking yellow means setup; blinking orange means calibration or homing; blinking red means a robot error. Robot errors retain the red indicator until corrected. Read `/status` for details and the last configured color.",
        "tags": [
          "methods"
        ]
      }
    },
    "/connect": {
      "post": {
        "tags": [
          "methods"
        ],
        "summary": "Begin to control the robot",
        "description": "Only one client at a time. The connection ends with /disconnect, 5 minutes after the last call with the token and at every restart. A running movement or update keeps it. Calling it again with the token gives the same token.",
        "requestBody": {
          "required": false,
          "content": {
            "application/json": {
              "schema": {
                "type": "object",
                "additionalProperties": false,
                "properties": {
                  "halt_after": { "type": "integer", "minimum": 3, "maximum": 300, "description": "The arm halts and forgets the waiting movements when no call with the token arrives for so many seconds. Without it all movements go on to their end." }
                }
              },
              "example": { "halt_after": 10 }
            }
          }
        },
        "responses": {
          "400": {
            "description": "The body is wrong."
          },
          "200": {
            "description": "Connected.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "required": ["token", "expires_after_seconds", "halt_after"],
                  "properties": {
                    "token": { "type": "string", "description": "32 letters and digits. Keep it out of addresses and logs." },
                    "expires_after_seconds": { "type": "integer", "example": 300 },
                    "halt_after": { "type": "integer", "example": 10, "description": "0: never." }
                  }
                }
              }
            }
          },
          "403": {
            "description": "The call comes from a web page that may not control the robot."
          },
          "409": {
            "description": "Somebody else is connected.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "required": ["error", "in_use_seconds"],
                  "properties": {
                    "error": { "type": "string" },
                    "in_use_seconds": { "type": "integer" }
                  }
                }
              }
            }
          }
        }
      }
    },
    "/disconnect": {
      "post": {
        "security": [{ "token": [] }],
        "tags": [
          "methods"
        ],
        "summary": "End the control of the robot",
        "description": "A running movement is halted and the waiting ones are gone. The robot is free for the next client at once.",
        "responses": {
          "200": {
            "description": "Disconnected."
          },
          "401": {
            "description": "The token is missing or no longer valid."
          }
        }
      }
    },
    "/stop": {
      "post": {
        "tags": [
          "methods"
        ],
        "summary": "Stop all motors",
        "description": "Cancels all motions and halts the motors, also while a motor reports an error or the robot is homing. The gripper keeps holding. The robot stays stopped and answers every /move with 409 until /release.",
        "responses": {
          "200": {
            "description": "Always, the motors are halted within the next 50 ms."
          }
        }
      }
    },
    "/release": {
      "post": {
        "security": [{ "token": [] }],
        "tags": [
          "methods"
        ],
        "summary": "Allow moving again after a stop",
        "description": "After /stop nothing moves by itself, the cancelled motions are gone. The arm does move after a restart that asks for it, and after a stall of the column, which is homed again. errors in /status says so before. Look at the robot before you call this. On a gamepad: hold Start for 2 seconds without moving a stick.",
        "responses": {
          "200": {
            "description": "Released, or it was not stopped."
          },
          "409": {
            "description": "An update is running."
          }
        }
      }
    },
    "/parameters": {
      "get": {
        "tags": [
          "methods"
        ],
        "summary": "Get all robot parameters",
        "responses": {
          "200": {
            "description": "All active parameters.",
            "content": {
              "application/json": {
                "schema": {
                  "$ref": "#/components/schemas/Parameters"
                }
              }
            }
          },
          "409": {
            "description": "Robot initializing, moving, or has queued motions.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "properties": {
                    "error": {
                      "type": "string"
                    }
                  }
                }
              }
            }
          }
        }
      },
      "post": {
        "security": [{ "token": [] }],
        "tags": [
          "methods"
        ],
        "summary": "Update and persist robot parameters",
        "description": "Partial update while robot is idle. Validate all fields before changing any. Units match GET: geometry in mm, velocity in steps/s, acceleration in 100 steps/s\u00b2, torque in servo load units (1..1000), DC factor 0..1. Values are not percentages. Derived servo-one settings, ramp distances and detected gripper type are read-only. movableZDistance is the column travel limit; recalibrate encoder if physical column travel changes. Existing stored settings are migrated on the next save.",
        "requestBody": {
          "required": true,
          "content": {
            "application/json": {
              "schema": {
                "type": "object",
                "additionalProperties": false,
                "minProperties": 1,
                "properties": {
                  "baseHeight": {
                    "type": "number",
                    "minimum": 0.0,
                    "maximum": 10000.0,
                    "description": "Millimeters."
                  },
                  "leadScrewDistance": {
                    "type": "number",
                    "minimum": 0.001,
                    "maximum": 10000.0,
                    "description": "Millimeters."
                  },
                  "armOneLength": {
                    "type": "number",
                    "minimum": 0.001,
                    "maximum": 10000.0,
                    "description": "Millimeters."
                  },
                  "armTwoLength": {
                    "type": "number",
                    "minimum": 0.001,
                    "maximum": 10000.0,
                    "description": "Millimeters."
                  },
                  "gripperHeight": {
                    "type": "number",
                    "minimum": 0.0,
                    "maximum": 10000.0,
                    "description": "Millimeters."
                  },
                  "cameraHeight": {
                    "type": "number",
                    "minimum": 0.0,
                    "maximum": 10000.0,
                    "description": "Millimeters."
                  },
                  "movableZDistance": {
                    "type": "number",
                    "minimum": 0.001,
                    "maximum": 10000.0,
                    "description": "Millimeters."
                  },
                  "dcSpeedFactor": {
                    "type": "number",
                    "minimum": 0.0,
                    "maximum": 1.0,
                    "description": "Multiplier 0..1."
                  },
                  "limitTorqueThreshold": {
                    "type": "integer",
                    "minimum": 1.0,
                    "maximum": 1000.0,
                    "description": "Servo load units, 1..1000."
                  },
                  "targetVelocitySteps": {
                    "type": "integer",
                    "minimum": 1.0,
                    "maximum": 1700.0,
                    "description": "Steps/s."
                  },
                  "targetAcceleration": {
                    "type": "integer",
                    "minimum": 1.0,
                    "maximum": 254.0,
                    "description": "100 steps/s\u00b2."
                  },
                  "targetTorque": {
                    "type": "integer",
                    "minimum": 1.0,
                    "maximum": 1000.0,
                    "description": "Servo load units, 1..1000."
                  }
                }
              },
              "example": {
                "armOneLength": 277.458,
                "cameraHeight": 5.201,
                "targetVelocitySteps": 1500
              }
            }
          }
        },
        "responses": {
          "200": {
            "description": "All active parameters.",
            "content": {
              "application/json": {
                "schema": {
                  "$ref": "#/components/schemas/Parameters"
                }
              }
            }
          },
          "400": {
            "description": "Unknown, read-only, nonfinite or out-of-range parameter.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "properties": {
                    "error": {
                      "type": "string"
                    }
                  }
                }
              }
            }
          },
          "409": {
            "description": "Robot initializing, moving, or has queued motions.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "properties": {
                    "error": {
                      "type": "string"
                    }
                  }
                }
              }
            }
          },
          "500": {
            "description": "NVS write or motor acceleration update failed; inspect error for whether settings were saved.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "properties": {
                    "error": {
                      "type": "string"
                    }
                  }
                }
              }
            }
          }
        }
      }
    },
		"/identify_gripper": {
			"post": {
        "security": [{ "token": [] }],
				"tags": [
					"methods"
				],
				"summary": "Identify attached gripper",
				"description": "Probes the gripper servo on the bus and updates the active gripper type and gripperHeight parameter.",
				"responses": {
					"200": {
						"description": "Gripper identification result.",
						"content": {
							"application/json": {
								"schema": {
									"type": "object",
									"additionalProperties": false,
									"required": [
										"detected",
										"gripper",
										"gripperHeight"
									],
									"properties": {
										"detected": {
											"type": "boolean",
											"example": true
										},
										"gripper": {
											"type": "integer",
											"enum": [
												0,
												1,
												3,
												7
											],
											"description": "Detected gripper wrist axes: 0, 1, 3; 7 means no gripper.",
											"example": 1
										},
										"gripperHeight": {
											"type": "number",
											"description": "Active gripper height in millimeters.",
											"example": 85.0
										}
									}
								}
							}
						}
					}
				}
			}
		},
		"/calibrate_gripper": {
			"post": {
        "security": [{ "token": [] }],
				"tags": [
					"methods"
				],
				"summary": "Calibrate gripper limits",
				"description": "Starts the gripper open/close calibration routine and saves min/max positions.",
				"responses": {
					"200": {
						"description": "Gripper calibration started.",
						"content": {
							"application/json": {
								"schema": {
									"type": "object",
									"additionalProperties": false,
									"required": [
										"message"
									],
									"properties": {
										"message": {
											"type": "string",
											"example": "Gripper calibration started"
										}
									}
								}
							}
						}
					},
					"409": {
						"description": "No gripper detected, stopped, or the robot moves.",
						"content": {
							"application/json": {
								"schema": {
									"type": "object",
									"properties": {
										"error": {
											"type": "string",
											"example": "No gripper detected"
										}
									}
								}
							}
						}
					}
				}
			}
		}
  },
  "tags": [
    {
      "name": "methods"
    }
  ],
  "components": {
    "securitySchemes": {
      "token": { "type": "http", "scheme": "bearer", "description": "The token from /connect" }
    },
    "schemas": {
      "Command": {
        "oneOf": [
          {
            "type": "object",
            "additionalProperties": false,
            "required": [
              "type",
              "x",
              "y",
              "z"
            ],
            "properties": {
              "type": {
                "type": "string",
                "enum": [
                  "move"
                ]
              },
              "x": {
                "type": "number"
              },
              "y": {
                "type": "number"
              },
              "z": {
                "type": "number"
              },
              "speedPercentage": {
                "type": "number",
                "minimum": 1,
                "maximum": 100,
                "default": 65,
                "description": "Movement speed: 1\u2013100%. Default 65%."
              }
            }
          },
          {
            "type": "object",
            "additionalProperties": false,
            "required": [
              "type",
              "x",
              "y",
              "z",
              "clearance_z"
            ],
            "properties": {
              "type": {
                "type": "string",
                "enum": [
                  "trajectory"
                ]
              },
              "x": {
                "type": "number"
              },
              "y": {
                "type": "number"
              },
              "z": {
                "type": "number"
              },
              "clearance_z": {
                "type": "number"
              },
              "speedPercentage": {
                "type": "number",
                "minimum": 1,
                "maximum": 100,
                "default": 65,
                "description": "Movement speed: 1\u2013100%. Default 65%."
              }
            }
          },
          {
            "type": "object",
            "additionalProperties": false,
            "required": [
              "type"
            ],
            "properties": {
              "type": {
                "type": "string",
                "enum": [
                  "joints"
                ]
              },
              "j1": {
                "type": "number",
                "description": "Base angle in degrees."
              },
              "j2": {
                "type": "number",
                "description": "Arm angle in degrees."
              },
              "j3": {
                "type": "number",
                "description": "Hand rotation angle in degrees."
              },
              "j4": {
                "type": "number",
                "description": "Hand pitch angle in degrees."
              },
              "j5": {
                "type": "number",
                "description": "Gripper rotation angle in degrees."
              },
              "p": {
                "type": "number",
                "description": "Column travel in millimeters."
              },
              "speedPercentage": {
                "type": "number",
                "minimum": 1,
                "maximum": 100,
                "default": 65,
                "description": "Movement speed: 1\u2013100%. Default 65%."
              }
            }
          },
          {
            "type": "object",
            "additionalProperties": false,
            "required": [
              "type",
              "percent"
            ],
            "properties": {
              "type": {
                "type": "string",
                "enum": [
                  "grip"
                ]
              },
              "percent": {
                "type": "number",
                "minimum": 0,
                "maximum": 100
              },
              "torque": {
                "type": "number",
                "minimum": 1,
                "maximum": 100,
                "default": 45,
                "description": "Grip torque: 1\u2013100%. Default 45%. A closing grip can finish when it contacts an object at this torque."
              },
              "speedPercentage": {
                "type": "number",
                "minimum": 1,
                "maximum": 100,
                "default": 65,
                "description": "Movement speed: 1\u2013100%. Default 65%."
              }
            }
          }
        ]
      },
      "CurrentMotion": {
        "type": "object",
        "required": [
          "description",
          "command",
          "remaining_commands"
        ],
        "properties": {
          "description": {
            "type": "string"
          },
          "command": {
            "$ref": "#/components/schemas/Command"
          },
          "remaining_commands": {
            "type": "array",
            "items": {
              "$ref": "#/components/schemas/Command"
            }
          },
          "state": {
            "type": "string",
            "enum": [
              "Failed"
            ],
            "description": "Only present when this motion has failed. Correct the problem, then resume or replace it."
          }
        }
      },
      "PendingMotion": {
        "type": "object",
        "required": [
          "description",
          "last_motion_ms",
          "commands"
        ],
        "properties": {
          "description": {
            "type": "string"
          },
          "last_motion_ms": {
            "type": "integer",
            "description": "Time this motion was submitted, milliseconds since startup."
          },
          "commands": {
            "type": "array",
            "items": {
              "$ref": "#/components/schemas/Command"
            }
          }
        }
      },
      "Parameters": {
        "type": "object",
        "additionalProperties": false,
        "properties": {
          "baseHeight": {
            "type": "number",
            "minimum": 0.0,
            "maximum": 10000.0,
            "description": "Millimeters."
          },
          "leadScrewDistance": {
            "type": "number",
            "minimum": 0.001,
            "maximum": 10000.0,
            "description": "Millimeters."
          },
          "armOneLength": {
            "type": "number",
            "minimum": 0.001,
            "maximum": 10000.0,
            "description": "Millimeters."
          },
          "armTwoLength": {
            "type": "number",
            "minimum": 0.001,
            "maximum": 10000.0,
            "description": "Millimeters."
          },
          "gripperHeight": {
            "type": "number",
            "minimum": 0.0,
            "maximum": 10000.0,
            "description": "Millimeters."
          },
          "cameraHeight": {
            "type": "number",
            "minimum": 0.0,
            "maximum": 10000.0,
            "description": "Millimeters."
          },
          "movableZDistance": {
            "type": "number",
            "minimum": 0.001,
            "maximum": 10000.0,
            "description": "Millimeters."
          },
          "dcSpeedFactor": {
            "type": "number",
            "minimum": 0.0,
            "maximum": 1.0,
            "description": "Multiplier 0..1."
          },
          "limitTorqueThreshold": {
            "type": "integer",
            "minimum": 1.0,
            "maximum": 1000.0,
            "description": "Servo load units, 1..1000."
          },
          "targetVelocitySteps": {
            "type": "integer",
            "minimum": 1.0,
            "maximum": 1700.0,
            "description": "Steps/s."
          },
          "targetAcceleration": {
            "type": "integer",
            "minimum": 1.0,
            "maximum": 254.0,
            "description": "100 steps/s\u00b2."
          },
          "targetTorque": {
            "type": "integer",
            "minimum": 1.0,
            "maximum": 1000.0,
            "description": "Servo load units, 1..1000."
          },
          "servoOneVelocity": {
            "type": "integer",
            "minimum": 0.0,
            "maximum": 3400.0,
            "readOnly": true,
            "description": "Steps/s."
          },
          "servoOneAcceleration": {
            "type": "integer",
            "minimum": 0.0,
            "maximum": 508.0,
            "readOnly": true,
            "description": "100 steps/s\u00b2."
          },
          "minStepsToFullSpeed1": {
            "type": "integer",
            "minimum": 0.0,
            "maximum": 65535.0,
            "readOnly": true,
            "description": "Derived distance in steps."
          },
          "minStepsToFullSpeed2": {
            "type": "integer",
            "minimum": 0.0,
            "maximum": 65535.0,
            "readOnly": true,
            "description": "Derived distance in steps."
          },
          "gripper": {
            "type": "integer",
            "enum": [
              0,
              1,
              3,
              7
            ],
            "readOnly": true,
            "description": "Detected gripper wrist axes: 0, 1, 3; 7 means no gripper."
          },
          "jointLimits": {
            "type": "object",
            "readOnly": true,
            "description": "Calibrated range of j1..j5 in degrees, only for motors that are found and calibrated. The column goes from 0 to movableZDistance.",
            "additionalProperties": {
              "type": "object",
              "properties": {
                "min": {
                  "type": "number"
                },
                "max": {
                  "type": "number"
                }
              }
            }
          }
        }
      }
    }
  }
})OPENAPI";
