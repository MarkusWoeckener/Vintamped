import sys
import os
import time

sys.path.insert(0, r'D:\DevProjects\Reaper-MCP')

from reaper_mcp.reaper_client import ReaperClient
from reaper_mcp_shared.error_codes import ReaperMCPError

client = ReaperClient()

print("Waiting for ReaperMCP server heartbeat...")
for i in range(15):
    try:
        res = client._send_command("track_get_all", timeout=2.0)
        print("Connected to Reaper! Track info:", res)
        break
    except Exception as e:
        print(f"Waiting ({i+1}/15)... {e}")
        time.sleep(1.0)
else:
    print("Could not connect to ReaperMCP server within 15 seconds.")
    sys.exit(1)

# Add WDF to Track 1
try:
    print("Adding WDF to Track 0...")
    res_add = client._send_command("setup_fx_chain", timeout=3.0, tracks=[
        {
            "track_index": 0,
            "fx_chain": [
                {"name": "VST3: WDF (MW-Guitars)", "add_mode": "find_or_add"}
            ]
        }
    ])
    print("FX Chain updated:", res_add)
    
    print("Showing UI for WDF...")
    res_ui = client._send_command("fx_show_ui", timeout=3.0, track_index=0, fx_index=0, show=True)
    print("UI shown:", res_ui)
except Exception as e:
    print("Error during FX setup:", e)
