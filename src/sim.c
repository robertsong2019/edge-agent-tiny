/*
 * Simulator — Run edge-agent-tiny on POSIX with mock sensors/actuators
 * 
 * gcc -I include -DPLATFORM_POSIX src/agent.c src/sim.c -o build/edge-agent-sim
 */

#include "agent.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>

static ea_agent_t* g_agent = NULL;

void handle_sigint(int sig) {
    (void)sig;
    if (g_agent) ea_agent_stop(g_agent);
}

// --- Mock Sensors ---
static int mock_moisture = 45;
static int mock_light = 800;

static const char* sensor_moisture(const char* params) {
    (void)params;
    static char buf[64];
    // Simulate slow drift
    mock_moisture += (rand() % 11) - 5;
    if (mock_moisture < 0) mock_moisture = 0;
    if (mock_moisture > 100) mock_moisture = 100;
    snprintf(buf, sizeof(buf), "{\"moisture\": %d, \"unit\": \"percent\"}", mock_moisture);
    return buf;
}

static const char* sensor_light(const char* params) {
    (void)params;
    static char buf[64];
    mock_light += (rand() % 201) - 100;
    if (mock_light < 0) mock_light = 0;
    if (mock_light > 2000) mock_light = 2000;
    snprintf(buf, sizeof(buf), "{\"lux\": %d}", mock_light);
    return buf;
}

// --- Mock Actuators ---
static const char* actuator_water(const char* params) {
    printf("💧 WATERING PLANT (params: %s)\n", params);
    mock_moisture = 70; // water raises moisture
    return "{\"status\": \"ok\", \"action\": \"watered\"}";
}

static const char* actuator_light_toggle(const char* params) {
    printf("💡 TOGGLE GROW LIGHT (params: %s)\n", params);
    return "{\"status\": \"ok\", \"action\": \"light_toggled\"}";
}

// --- Mock LLM API Call ---
// In simulation, we implement a simple rule-based "LLM"
// Real version would POST to OpenAI-compatible endpoint
static ea_result_t sim_api_call(const char* messages_json,
                                 char* response, 
                                 uint32_t response_size) {
    (void)messages_json;
    
    // Parse moisture from observation (cheap simulation of LLM reasoning)
    const char* m_str = strstr(messages_json, "\"moisture\":");
    int moisture = 50;
    if (m_str) {
        moisture = atoi(m_str + 11);
    }
    
    const char* l_str = strstr(messages_json, "\"lux\":");
    int lux = 500;
    if (l_str) {
        lux = atoi(l_str + 6);
    }
    
    // Simulate LLM decision
    if (moisture < 30) {
        snprintf(response, response_size,
            "Observation: moisture is low at %d%%. "
            "tool:actuator_water({\"duration\": 5})", moisture);
    } else if (lux < 200) {
        snprintf(response, response_size,
            "Observation: light is low at %d lux. "
            "tool:actuator_light_toggle({\"state\": true})", lux);
    } else {
        snprintf(response, response_size,
            "All good. Moisture: %d%%, Light: %d lux. No action needed.", 
            moisture, lux);
    }
    
    printf("[sim-llm] Response: %s\n", response);
    return EA_OK;
}

int main(int argc, char** argv) {
    srand(time(NULL));
    
    uint32_t interval_ms = 5000; // 5s for demo
    
    // Parse args
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--interval") == 0 && i + 1 < argc) {
            interval_ms = atoi(argv[++i]);
        }
    }
    
    // Create agent
    ea_agent_t* agent = ea_agent_create("plant-monitor");
    g_agent = agent;
    
    // Configure
    ea_agent_set_prompt(agent,
        "You are a plant care agent. Check moisture and light. "
        "Water if dry (<30%). Turn on light if dark. Be conservative.");
    
    ea_agent_set_interval(agent, interval_ms);
    agent->api_call = sim_api_call;
    
    // Register tools
    ea_agent_register_tool(agent, "read_moisture", 
                           "Read soil moisture percentage", sensor_moisture);
    ea_agent_register_tool(agent, "read_light",
                           "Read ambient light in lux", sensor_light);
    ea_agent_register_tool(agent, "actuator_water",
                           "Water the plant for N seconds", actuator_water);
    ea_agent_register_tool(agent, "actuator_light_toggle",
                           "Toggle grow light on/off", actuator_light_toggle);
    
    // Handle Ctrl+C gracefully
    signal(SIGINT, handle_sigint);
    
    printf("🌱 Edge Agent Simulator — Plant Monitor\n");
    printf("   Interval: %ums | Tools: %d\n", interval_ms, agent->tool_count);
    printf("   Press Ctrl+C to stop\n\n");
    
    // Run!
    ea_result_t result = ea_agent_run(agent);
    
    ea_agent_destroy(agent);
    return result;
}
