#ifndef EDGE_AGENT_H
#define EDGE_AGENT_H

#include <stdint.h>
#include <stdbool.h>

// --- Configuration (tune for your target) ---
#define EA_MAX_TOOLS       16
#define EA_MAX_PROMPT_LEN  1024
#define EA_MAX_RESPONSE    4096
#define EA_HISTORY_TURNS   3      // sliding window of last N turns
#define EA_TOOL_NAME_LEN   32
#define EA_TOOL_DESC_LEN   128

// --- Types ---
typedef enum {
    EA_OK = 0,
    EA_ERR_MEMORY,
    EA_ERR_API,
    EA_ERR_TOOL,
    EA_ERR_NETWORK
} ea_result_t;

typedef enum {
    EA_STATE_IDLE,
    EA_STATE_OBSERVING,
    EA_STATE_THINKING,
    EA_STATE_ACTING,
    EA_STATE_ERROR
} ea_state_t;

// Tool callback: receives JSON params string, returns result string
// Result string must be static or heap-allocated (not stack)
typedef const char* (*ea_tool_fn)(const char* params);

typedef struct {
    char name[EA_TOOL_NAME_LEN];
    char description[EA_TOOL_DESC_LEN];
    ea_tool_fn callback;
} ea_tool_t;

typedef struct {
    char role[8];     // "user" | "assistant" | "tool"
    char content[EA_MAX_RESPONSE];
} ea_message_t;

typedef struct {
    char  system_prompt[EA_MAX_PROMPT_LEN];
    ea_tool_t tools[EA_MAX_TOOLS];
    int   tool_count;
    ea_message_t history[EA_HISTORY_TURNS * 2]; // user+assistant per turn
    int   history_len;
    ea_state_t state;
    char  name[32];
    uint32_t loop_interval_ms;
    bool  running;

    // Platform-specific transport (set by platform layer)
    ea_result_t (*api_call)(const char* messages_json, 
                            char* response, 
                            uint32_t response_size);
} ea_agent_t;

// --- Core API ---
ea_agent_t* ea_agent_create(const char* name);
void        ea_agent_destroy(ea_agent_t* agent);

ea_result_t ea_agent_set_prompt(ea_agent_t* agent, const char* prompt);
ea_result_t ea_agent_register_tool(ea_agent_t* agent, 
                                    const char* name, 
                                    const char* description,
                                    ea_tool_fn callback);
ea_result_t ea_agent_set_interval(ea_agent_t* agent, uint32_t ms);

// Main agent loop — blocks until ea_agent_stop()
ea_result_t ea_agent_run(ea_agent_t* agent);
void        ea_agent_stop(ea_agent_t* agent);

// --- Agent Loop Steps (can be called individually) ---
ea_result_t ea_observe(ea_agent_t* agent, char* observation, uint32_t size);
ea_result_t ea_think(ea_agent_t* agent, const char* observation);
ea_result_t ea_act(ea_agent_t* agent);

// --- Utility ---
const char* ea_state_string(ea_state_t state);

#endif // EDGE_AGENT_H
