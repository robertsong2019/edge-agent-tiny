/*
 * edge-agent-tiny — Core Agent Loop
 * 
 * The Observe → Think → Act cycle, in ~300 lines of C.
 * Designed to compile on ESP32, Pico W, or any POSIX system.
 */

#include "agent.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#ifdef PLATFORM_POSIX
#include <unistd.h>
#define ea_sleep_ms(ms) usleep((ms) * 1000)
#else
// Platform must provide ea_sleep_ms()
extern void ea_sleep_ms(uint32_t ms);
#endif

// --- Agent Lifecycle ---

ea_agent_t* ea_agent_create(const char* name) {
    ea_agent_t* agent = (ea_agent_t*)calloc(1, sizeof(ea_agent_t));
    if (!agent) return NULL;
    
    strncpy(agent->name, name, sizeof(agent->name) - 1);
    agent->state = EA_STATE_IDLE;
    agent->loop_interval_ms = 60000; // default 60s
    agent->tool_count = 0;
    agent->history_len = 0;
    agent->running = false;
    agent->api_call = NULL;
    
    return agent;
}

void ea_agent_destroy(ea_agent_t* agent) {
    if (agent) free(agent);
}

ea_result_t ea_agent_set_prompt(ea_agent_t* agent, const char* prompt) {
    if (!agent || !prompt) return EA_ERR_MEMORY;
    strncpy(agent->system_prompt, prompt, EA_MAX_PROMPT_LEN - 1);
    return EA_OK;
}

ea_result_t ea_agent_register_tool(ea_agent_t* agent, 
                                    const char* name,
                                    const char* description,
                                    ea_tool_fn callback) {
    if (!agent || agent->tool_count >= EA_MAX_TOOLS) return EA_ERR_TOOL;
    
    ea_tool_t* tool = &agent->tools[agent->tool_count];
    strncpy(tool->name, name, EA_TOOL_NAME_LEN - 1);
    strncpy(tool->description, description, EA_TOOL_DESC_LEN - 1);
    tool->callback = callback;
    agent->tool_count++;
    
    return EA_OK;
}

ea_result_t ea_agent_set_interval(ea_agent_t* agent, uint32_t ms) {
    if (!agent) return EA_ERR_MEMORY;
    agent->loop_interval_ms = ms;
    return EA_OK;
}

// --- History Management (sliding window) ---

static void history_push(ea_agent_t* agent, const char* role, const char* content) {
    // Shift left if full
    if (agent->history_len >= EA_HISTORY_TURNS * 2) {
        // Remove oldest pair (2 messages)
        memmove(agent->history, 
                agent->history + 2, 
                sizeof(ea_message_t) * (agent->history_len - 2));
        agent->history_len -= 2;
    }
    
    ea_message_t* msg = &agent->history[agent->history_len++];
    strncpy(msg->role, role, sizeof(msg->role) - 1);
    strncpy(msg->content, content, EA_MAX_RESPONSE - 1);
}

// --- Observe: Collect tool outputs as observations ---

ea_result_t ea_observe(ea_agent_t* agent, char* observation, uint32_t size) {
    agent->state = EA_STATE_OBSERVING;
    
    uint32_t offset = 0;
    observation[0] = '\0';
    
    // Call each tool and collect results
    for (int i = 0; i < agent->tool_count; i++) {
        ea_tool_t* tool = &agent->tools[i];
        
        // Simple heuristic: sensor tools have "read_" prefix
        // In real impl, tools would have type flags
        if (strncmp(tool->name, "read_", 5) == 0) {
            const char* result = tool->callback("{}");
            if (result) {
                int written = snprintf(observation + offset, size - offset,
                    "%s%s: %s", (offset > 0 ? "\n" : ""),
                    tool->name, result);
                if (written > 0 && (uint32_t)(offset + written) < size) {
                    offset += written;
                }
            }
        }
    }
    
    if (offset == 0) {
        strncpy(observation, "No sensor data available.", size);
    }
    
    agent->state = EA_STATE_IDLE;
    return EA_OK;
}

// --- Think: Send observation + history to LLM ---

ea_result_t ea_think(ea_agent_t* agent, const char* observation) {
    if (!agent->api_call) return EA_ERR_API;
    
    agent->state = EA_STATE_THINKING;
    
    // Push observation as user message
    history_push(agent, "user", observation);
    
    // Build messages JSON (simplified — real impl would use proper JSON lib)
    // For now, we pass through the platform's api_call
    char response[EA_MAX_RESPONSE];
    ea_result_t result = agent->api_call(observation, response, sizeof(response));
    
    if (result == EA_OK) {
        history_push(agent, "assistant", response);
    }
    
    agent->state = EA_STATE_IDLE;
    return result;
}

// --- Act: Parse LLM response and execute tool calls ---

ea_result_t ea_act(ea_agent_t* agent) {
    agent->state = EA_STATE_ACTING;
    
    if (agent->history_len == 0) {
        agent->state = EA_STATE_IDLE;
        return EA_OK;
    }
    
    // Get last assistant message
    ea_message_t* last = &agent->history[agent->history_len - 1];
    
    // Simple tool call parsing: look for "tool:tool_name(params)" pattern
    // Real impl would parse JSON function_call from LLM response
    char* tool_marker = strstr(last->content, "tool:");
    while (tool_marker) {
        tool_marker += 5; // skip "tool:"
        
        // Extract tool name
        char tool_name[EA_TOOL_NAME_LEN] = {0};
        char params[256] = {0};
        
        char* paren = strchr(tool_marker, '(');
        if (paren) {
            size_t name_len = paren - tool_marker;
            if (name_len >= EA_TOOL_NAME_LEN) name_len = EA_TOOL_NAME_LEN - 1;
            strncpy(tool_name, tool_marker, name_len);
            
            // Extract params
            char* end = strchr(paren, ')');
            if (end) {
                size_t param_len = end - paren - 1;
                if (param_len >= sizeof(params)) param_len = sizeof(params) - 1;
                strncpy(params, paren + 1, param_len);
            }
        }
        
        // Find and execute tool
        for (int i = 0; i < agent->tool_count; i++) {
            if (strcmp(agent->tools[i].name, tool_name) == 0) {
                const char* result = agent->tools[i].callback(params);
                (void)result; // In real impl, log this
                break;
            }
        }
        
        // Look for next tool call
        tool_marker = strstr(tool_marker, "tool:");
    }
    
    agent->state = EA_STATE_IDLE;
    return EA_OK;
}

// --- Main Loop ---

ea_result_t ea_agent_run(ea_agent_t* agent) {
    if (!agent) return EA_ERR_MEMORY;
    if (!agent->api_call) return EA_ERR_API;
    
    agent->running = true;
    char observation[EA_MAX_RESPONSE];
    
    printf("[edge-agent] Agent '%s' starting (interval: %ums)\n", 
           agent->name, agent->loop_interval_ms);
    
    while (agent->running) {
        ea_result_t r;
        
        r = ea_observe(agent, observation, sizeof(observation));
        if (r != EA_OK) {
            agent->state = EA_STATE_ERROR;
            printf("[edge-agent] Observe failed: %d\n", r);
            ea_sleep_ms(agent->loop_interval_ms);
            continue;
        }
        
        printf("[edge-agent] Observation: %.80s...\n", observation);
        
        r = ea_think(agent, observation);
        if (r != EA_OK) {
            agent->state = EA_STATE_ERROR;
            printf("[edge-agent] Think failed: %d\n", r);
            ea_sleep_ms(agent->loop_interval_ms);
            continue;
        }
        
        r = ea_act(agent);
        if (r != EA_OK) {
            printf("[edge-agent] Act failed: %d\n", r);
        }
        
        agent->state = EA_STATE_IDLE;
        ea_sleep_ms(agent->loop_interval_ms);
    }
    
    printf("[edge-agent] Agent '%s' stopped.\n", agent->name);
    return EA_OK;
}

void ea_agent_stop(ea_agent_t* agent) {
    if (agent) agent->running = false;
}

const char* ea_state_string(ea_state_t state) {
    switch (state) {
        case EA_STATE_IDLE:      return "IDLE";
        case EA_STATE_OBSERVING: return "OBSERVING";
        case EA_STATE_THINKING:  return "THINKING";
        case EA_STATE_ACTING:    return "ACTING";
        case EA_STATE_ERROR:     return "ERROR";
        default:                 return "UNKNOWN";
    }
}
