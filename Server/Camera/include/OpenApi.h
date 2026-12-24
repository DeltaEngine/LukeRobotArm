#pragma once

static const char openApiJSON[] = R"OPENAPI({
  "openapi": "3.0.3",
  "info": {
    "title": "Luke Vision API",
    "version": "2.0.0",
    "description": "Everybody may read. Only one client at a time can change something: `/connect` gives it a token for the header `Authorization: Bearer <token>`. On this page press Authorize and enter the token. The robot pairs without one.\n\nVision LEDs, pairing, calibration, audio subsystem and USB camera diagnostics. GET /status uses port 80. MJPEG stream uses port 81 at /. Robot settings use robot GET/POST /parameters."
  },
  "paths": {
    "/connect": {
      "post": {
        "tags": [
          "methods"
        ],
        "summary": "Begin to use the module",
        "description": "Only one client at a time. The connection ends with /disconnect, 5 minutes after the last call with the token and at every restart. A running update keeps it. Calling it again with the token gives the same token.",
        "requestBody": {
          "required": false,
          "content": {
            "application/json": {
              "schema": {
                "type": "object",
                "additionalProperties": false,
                "properties": {
                  "halt_after": { "type": "integer", "minimum": 3, "maximum": 300, "description": "For the robot. Nothing moves here, so it has no effect." }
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
            "description": "The call comes from a web page that may not use the module."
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
        "summary": "End the use of the module",
        "description": "The module is free for the next client at once.",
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
    "/beep": {
      "post": {
        "security": [{ "token": [] }],
        "tags": [
          "methods"
        ],
        "summary": "Play alert chime",
        "description": "Queues a multi-tone alert chime to the onboard speaker.",
        "responses": {
          "200": {
            "description": "Chime queued successfully.",
            "content": {
              "text/plain": {
                "schema": {
                  "type": "string",
                  "example": "OK: Chime Queued"
                }
              }
            }
          }
        }
      }
    },
    "/speak": {
      "get": {
        "security": [{ "token": [] }],
        "tags": [
          "methods"
        ],
        "summary": "Play pre-baked audio phrase",
        "description": "Plays an offline phrase stored in flash, after what Luke is saying. It plays even while the web app suppresses Luke's voice (POST /voice).",
        "parameters": [
          {
            "name": "phrase",
            "in": "query",
            "required": true,
            "description": "Phrase identifier to play.",
            "schema": {
              "type": "string",
              "enum": [
                "hello",
                "luke_ready",
                "moving",
                "move_finished",
                "wifi_connected",
                "wifi_disconnected",
                "robots_rock",
                "first_boot",
                "setup_wifi",
                "wifi_failed",
                "no_internet",
                "motors_not_connected",
                "motor_not_responding",
                "wake",
                "still_listening",
                "say_hi_luke",
                "goodbye",
                "commands",
                "how_are_you",
                "my_name",
                "welcome",
                "robot_ip",
                "robot_ip_unknown",
                "camera_ip",
                "no_ip_address",
                "moving_up",
                "moving_down",
                "moving_left",
                "moving_right",
                "moving_forward",
                "moving_backward",
                "rotating_left",
                "rotating_right",
                "grabbing",
                "releasing",
                "stopping",
                "position_stored",
                "repeating",
                "positions_cleared",
                "going_to_position",
                "object_remembered",
                "going_to_object",
                "unknown_position",
                "nothing_to_repeat",
                "robot_unreachable",
                "arm_not_ready",
                "move_failed",
                "digit_0",
                "digit_1",
                "digit_2",
                "digit_3",
                "digit_4",
                "digit_5",
                "digit_6",
                "digit_7",
                "digit_8",
                "digit_9",
                "dot"
              ]
            }
          }
        ],
        "responses": {
          "200": {
            "description": "Phrase playback queued.",
            "content": {
              "text/plain": {
                "schema": {
                  "type": "string",
                  "example": "OK"
                }
              }
            }
          },
          "400": {
            "description": "Missing 'phrase' query parameter, or not one of the phrases.",
            "content": {
              "text/plain": {
                "schema": {
                  "type": "string",
                  "example": "Missing 'phrase' param"
                }
              }
            }
          }
        }
      }
    },
    "/play_audio": {
      "post": {
        "security": [{ "token": [] }],
        "tags": [
          "methods"
        ],
        "summary": "Stream raw PCM audio",
        "description": "Streams raw 16 kHz 16-bit mono PCM chunks into the speaker ring buffer. To use it, use any tool to generate a 16 kHz 16-bit mono PCM stream and download it as a binary file. ",
        "requestBody": {
          "required": true,
          "description": "Raw 16 kHz 16-bit mono PCM binary stream.",
          "content": {
            "application/octet-stream": {
              "schema": {
                "type": "string",
                "format": "binary"
              }
            }
          }
        },
        "responses": {
          "200": {
            "description": "Stream chunk accepted.",
            "content": {
              "text/plain": {
                "schema": {
                  "type": "string",
                  "example": "Stream Accepted"
                }
              }
            }
          }
        }
      }
    },
    "/voice": {
      "get": {
        "tags": [
          "methods"
        ],
        "summary": "What Luke says",
        "description": "The flash phrase playing now (one of /speak's), for the web app to show. Short phrases can end between two polls: spoken counts every phrase started since boot and last_phrase is the latest one. listening is true between a wake phrase (\"hi luke\") and a goodbye phrase (\"bye luke\").",
        "responses": {
          "200": {
            "description": "Voice state.",
            "content": {
              "application/json": {
                "schema": {
                  "$ref": "#/components/schemas/VoiceState"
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
        "summary": "Suppress Luke's own voice",
        "description": "For the web app's voice mode, while it talks to the user itself: {\"suppress\": true} keeps Luke from listening and from saying his own phrases, except errors (motors, communication, Wi-Fi, internet). Phrases asked for with /speak and audio sent to /play_audio still play. It lasts 60 s, so repeat it while in voice mode; {\"suppress\": false} ends it at once. Afterwards Luke has to be woken with \"hi luke\" again.",
        "requestBody": {
          "required": true,
          "content": {
            "application/json": {
              "schema": {
                "type": "object",
                "additionalProperties": false,
                "required": [
                  "suppress"
                ],
                "properties": {
                  "suppress": {
                    "type": "boolean",
                    "example": true
                  }
                }
              }
            }
          }
        },
        "responses": {
          "200": {
            "description": "The voice state afterwards.",
            "content": {
              "application/json": {
                "schema": {
                  "$ref": "#/components/schemas/VoiceState"
                }
              }
            }
          },
          "400": {
            "description": "suppress missing or not a boolean."
          }
        }
      }
    },
    "/color": {
      "post": {
        "security": [{ "token": [] }],
        "responses": {
          "200": {
            "description": "Color command issued. Response body is empty."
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
        "description": "Set RGB components from 0 to 255. Default mode is `solid`. RGB 0,0,0 turns strip off. An animation can be selected without RGB values.\n\n| Mode | Behavior | Example |\n|---|---|---|\n| solid | Fixed color. | `{\"r\":0,\"g\":0,\"b\":255}` |\n| blink | Alternate color and off every 500 ms. | `{\"r\":0,\"g\":0,\"b\":255,\"mode\":\"blink\"}` |\n| white_swap | Alternate selected color and white every 500 ms. | `{\"r\":0,\"g\":255,\"b\":0,\"mode\":\"white_swap\"}` |\n| rgb_slow | Cycle red, green, blue every 500 ms. | `{\"mode\":\"rgb_slow\"}` |\n| rgb_fast | Cycle red, green, blue every 250 ms. | `{\"mode\":\"rgb_fast\"}` |\n| rgbw_slow | Cycle red, green, blue, white every 500 ms. | `{\"mode\":\"rgbw_slow\"}` |\n| rgbw_fast | Cycle red, green, blue, white every 250 ms. | `{\"mode\":\"rgbw_fast\"}` |",
        "tags": [
          "methods"
        ]
      }
    },
    "/intrinsics": {
      "get": {
        "tags": [
          "methods"
        ],
        "summary": "Get camera intrinsics",
        "responses": {
          "200": {
            "description": "Calibration values.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "properties": {
                    "fx": {
                      "type": "number"
                    },
                    "fy": {
                      "type": "number"
                    },
                    "cx": {
                      "type": "number"
                    },
                    "cy": {
                      "type": "number"
                    },
                    "d1": {
                      "type": "number"
                    },
                    "d2": {
                      "type": "number"
                    },
                    "d3": {
                      "type": "number"
                    },
                    "d4": {
                      "type": "number"
                    },
                    "d5": {
                      "type": "number"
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
        "summary": "Set camera intrinsics",
        "description": "Replaces calibration values; omitted fields become zero.",
        "requestBody": {
          "required": true,
          "content": {
            "application/json": {
              "schema": {
                "type": "object",
                "properties": {
                  "fx": {
                    "type": "number"
                  },
                  "fy": {
                    "type": "number"
                  },
                  "cx": {
                    "type": "number"
                  },
                  "cy": {
                    "type": "number"
                  },
                  "d1": {
                    "type": "number"
                  },
                  "d2": {
                    "type": "number"
                  },
                  "d3": {
                    "type": "number"
                  },
                  "d4": {
                    "type": "number"
                  },
                  "d5": {
                    "type": "number"
                  }
                }
              }
            }
          }
        },
        "responses": {
          "200": {
            "description": "Calibration updated."
          },
          "400": {
            "description": "Invalid JSON object."
          }
        }
      }
    },
    "/extrinsics": {
      "get": {
        "tags": [
          "methods"
        ],
        "summary": "Get camera extrinsics",
        "responses": {
          "200": {
            "description": "Calibration values.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "properties": {
                    "offset_x": {
                      "type": "number",
                      "default": 0
                    },
                    "offset_y": {
                      "type": "number",
                      "default": 0
                    },
                    "offset_z": {
                      "type": "number",
                      "default": 0
                    },
                    "roll": {
                      "type": "number",
                      "default": 0
                    },
                    "pitch": {
                      "type": "number",
                      "default": 0
                    },
                    "yaw": {
                      "type": "number",
                      "default": 0
                    },
                    "arm1Error": {
                      "type": "number",
                      "default": 0
                    },
                    "arm2Error": {
                      "type": "number",
                      "default": 0
                    },
                    "leadScrewDispError": {
                      "type": "number",
                      "default": 0
                    },
                    "leadScrewAngleError": {
                      "type": "number",
                      "default": 0
                    }
                  }
                }
              }
            }
          }
        },
        "post": {
          "tags": [
            "methods"
          ],
          "summary": "Set camera extrinsics",
          "description": "Replaces calibration values; omitted fields become zero.",
          "requestBody": {
            "required": true,
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "properties": {
                    "offset_x": {
                      "type": "number",
                      "default": 0
                    },
                    "offset_y": {
                      "type": "number",
                      "default": 0
                    },
                    "offset_z": {
                      "type": "number",
                      "default": 0
                    },
                    "roll": {
                      "type": "number",
                      "default": 0
                    },
                    "pitch": {
                      "type": "number",
                      "default": 0
                    },
                    "yaw": {
                      "type": "number",
                      "default": 0
                    },
                    "arm1Error": {
                      "type": "number",
                      "default": 0
                    },
                    "arm2Error": {
                      "type": "number",
                      "default": 0
                    },
                    "leadScrewDispError": {
                      "type": "number",
                      "default": 0
                    },
                    "leadScrewAngleError": {
                      "type": "number",
                      "default": 0
                    }
                  }
                }
              }
            }
          },
          "responses": {
            "200": {
              "description": "Calibration updated."
            },
            "400": {
              "description": "Invalid JSON object."
            }
          }
        }
      }
    },
    "/register": {
      "post": {
        "security": [{ "token": [] }],
        "tags": [
          "methods"
        ],
        "summary": "Register, reconnect or clear robot pairing",
        "requestBody": {
          "required": false,
          "content": {
            "text/plain": {
              "schema": {
                "type": "string",
                "description": "Exact case-sensitive pairing ID, generated by robot from its MAC suffix. Caller IP is detected automatically. Empty or whitespace-only body clears pairing.",
                "minLength": 0,
                "maxLength": 96
              },
              "examples": {
                "register": {
                  "value": "Luke-A1B2C3"
                },
                "reset": {
                  "summary": "Clear robot pairing",
                  "value": ""
                }
              }
            }
          }
        },
        "responses": {
          "200": {
            "description": "Camera calibration returned for registration. Reset confirms pairing and WiFi cleared, then restarts for ESP-NOW setup after response connection closes.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object"
                }
              }
            }
          },
          "409": {
            "description": "Paired to a different robot."
          },
          "400": {
            "description": "Oversized or fragmented robot ID."
          },
          "500": {
            "description": "Pairing could not be saved or cleared, or WiFi settings could not be cleared. On WiFi failure, pairing is already cleared; retry reset."
          }
        },
        "description": "Send exact robot pairing ID as text/plain, for example Luke-A1B2C3 (case-sensitive MAC suffix), separate from mDNS hostname luke.local. Vision uses caller source IP as robotIP. First registration saves identity in flash (pairing/robot_mac). Same robot can register again to refresh robotIP without rewriting flash. robotIP is RAM only: Vision can recover it by resolving luke.local at startup, or through registration. Robot registers when discovering Vision after startup. Both cases return camera calibration. Empty, whitespace-only or missing body clears saved pairing, robotIP and persistent WiFi settings, preserving camera calibration. Vision returns confirmation then reboots into ESP-NOW provisioning so new robot supplies WiFi credentials. Its IP may change. Without reset, a different robot receives HTTP 409."
      }
    },
    "/status": {
      "get": {
        "tags": [
          "methods"
        ],
        "summary": "Get USB camera status and errors",
        "description": "Available on port 80 without UART. Reports requested mode, advertised modes, frame counters, latest driver errors and recent native USB/UVC log messages. cameraEnumerated=false means UVC enumeration has not succeeded; inspect usb.lastDriverError and usbLog. open_failed/start_failed with modes means a camera was found but opening or negotiation failed. Streaming is not proof of incoming frames: inspect valid and lastAgeMs.",
        "responses": {
          "200": {
            "description": "Current camera diagnostics, including when camera is unavailable.",
            "content": {
              "application/json": {
                "schema": {
                  "type": "object",
                  "properties": {
                    "state": {
                      "type": "string",
                      "description": "Startup, waiting_for_camera, open_failed, start_failed, waiting_for_frame, streaming, stalled, disconnected or other failure stage."
                    },
                    "usb": {
                      "type": "object",
                      "properties": {
                        "hostInstalled": {
                          "type": "boolean"
                        },
                        "uvcInstalled": {
                          "type": "boolean"
                        },
                        "cameraEnumerated": {
                          "type": "boolean"
                        },
                        "deviceAddress": {
                          "type": "integer"
                        },
                        "deviceAddresses": {
                          "type": "array",
                          "items": {
                            "type": "integer"
                          },
                          "description": "USB devices enumerated by host, including devices not recognized as UVC. Empty means no device completed USB enumeration."
                        },
                        "deviceListError": {
                          "type": "string",
                          "description": "Result of querying native USB device list; present when host is installed."
                        },
                        "descriptorLimitBytes": {
                          "type": "integer"
                        },
                        "lastDriverError": {
                          "type": "string",
                          "description": "Retained native USB/UVC error or warning, unaffected by repeated open retries."
                        }
                      }
                    },
                    "requested": {
                      "type": "object",
                      "properties": {
                        "width": {
                          "type": "integer"
                        },
                        "height": {
                          "type": "integer"
                        },
                        "fps": {
                          "type": "number"
                        },
                        "format": {
                          "type": "string"
                        }
                      }
                    },
                    "frames": {
                      "type": "object",
                      "properties": {
                        "received": {
                          "type": "integer"
                        },
                        "valid": {
                          "type": "integer"
                        },
                        "dropped": {
                          "type": "integer"
                        },
                        "overflows": {
                          "type": "integer"
                        },
                        "transferErrors": {
                          "type": "integer"
                        },
                        "lastDropReason": {
                          "type": "string"
                        },
                        "lastSizeBytes": {
                          "type": "integer"
                        },
                        "lastAgeMs": {
                          "type": "integer",
                          "nullable": true
                        }
                      }
                    },
                    "modes": {
                      "type": "array",
                      "description": "Advertised camera modes. Empty before compatible UVC device enumerates.",
                      "items": {
                        "type": "object",
                        "properties": {
                          "format": {
                            "type": "string"
                          },
                          "formatId": {
                            "type": "integer"
                          },
                          "width": {
                            "type": "integer"
                          },
                          "height": {
                            "type": "integer"
                          },
                          "defaultFps": {
                            "type": "number"
                          },
                          "fps": {
                            "type": "array",
                            "items": {
                              "type": "number"
                            }
                          },
                          "fpsTruncated": {
                            "type": "boolean"
                          },
                          "minFps": {
                            "type": "number"
                          },
                          "maxFps": {
                            "type": "number"
                          }
                        }
                      }
                    },
                    "lastError": {
                      "type": "object",
                      "properties": {
                        "operation": {
                          "type": "string"
                        },
                        "code": {
                          "type": "integer"
                        },
                        "name": {
                          "type": "string"
                        }
                      }
                    },
                    "usbLog": {
                      "type": "array",
                      "items": {
                        "type": "string"
                      },
                      "description": "Last eight native USB/UVC log messages, maximum 199 characters each."
                    },
                    "freeHeapBytes": {
                      "type": "integer"
                    },
                    "freePsramBytes": {
                      "type": "integer"
                    },
                    "wifiRssiDbm": {
                      "type": "integer"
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
  "components": {
    "securitySchemes": {
      "token": { "type": "http", "scheme": "bearer", "description": "The token from /connect" }
    },
    "schemas": {
      "VoiceState": {
        "type": "object",
        "properties": {
          "speaking": {
            "type": "boolean",
            "description": "A flash phrase is playing right now."
          },
          "phrase": {
            "type": "string",
            "nullable": true,
            "example": "motors_not_connected"
          },
          "text": {
            "type": "string",
            "nullable": true,
            "example": "My motors are not connected."
          },
          "error": {
            "type": "boolean",
            "description": "The phrase playing is a problem report, said even while suppressed."
          },
          "spoken": {
            "type": "integer",
            "description": "Phrases started since boot."
          },
          "last_phrase": {
            "type": "string",
            "nullable": true,
            "example": "moving_up"
          },
          "last_text": {
            "type": "string",
            "nullable": true,
            "example": "Moving up."
          },
          "listening": {
            "type": "boolean",
            "description": "Between \"hi luke\" and \"bye luke\"."
          },
          "suppressed": {
            "type": "boolean"
          },
          "suppressed_seconds": {
            "type": "integer",
            "description": "Until Luke listens and talks again unless the web app repeats POST /voice."
          }
        }
      }
    }
  },
  "tags": [
    {
      "name": "methods"
    }
  ]
})OPENAPI";

static const char swaggerUi[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Luke Vision API</title><link rel="stylesheet" href="https://unpkg.com/swagger-ui-dist@4.5.0/swagger-ui.css"></head><body><div id="swagger-ui"></div><script src="https://unpkg.com/swagger-ui-dist@4.5.0/swagger-ui-bundle.js"></script><script>SwaggerUIBundle({url:'/swagger.json',dom_id:'#swagger-ui',validatorUrl:null});</script></body></html>)HTML";
