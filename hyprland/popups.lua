-- Closing a bar popup makes Hyprland restore keyboard focus. On an empty workspace it can pick a window
-- on a hidden special workspace and show it. Hide it again in that case.
local popups = {}
for _, name in ipairs({"audio-menu", "bt-menu", "drives-menu", "media", "clock", "notif-panel",
    "control", "tray-menu", "island-card"}) do
    popups["end4pC-" .. name] = true
    end

    local hidden = {} -- popups opened while no special workspace was visible

    hl.on("layer.opened", function(layer)
    if not popups[layer.namespace] or not layer.monitor then return end
        hidden[layer.namespace] = not layer.monitor.active_special_workspace
        end)

    hl.on("layer.closed", function(layer)
    if not popups[layer.namespace] or not hidden[layer.namespace] then return end
        hidden[layer.namespace] = nil

        local monitor = layer.monitor
        if not monitor then return end
            local workspace = monitor.active_workspace

            -- Let Hyprland restore focus before checking.
            hl.timer(function()
            local special = monitor.active_special_workspace
            if special and hl.get_active_monitor() == monitor and monitor.active_workspace == workspace then
                local name = (special.addressable_name or special.name):gsub("^special:", "")
                hl.dispatch(hl.dsp.workspace.toggle_special(name))
                end
                end, { type = "oneshot", timeout = 1 })
            end)
