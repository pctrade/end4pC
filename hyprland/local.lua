-- Empêche la fermeture d'un popup de la barre d'afficher le special workspace
local popups = {
    ["end4pC-audio-menu"]  = true,
    ["end4pC-bt-menu"]     = true,
    ["end4pC-drives-menu"] = true,
    ["end4pC-media"]       = true,
    ["end4pC-clock"]       = true,
    ["end4pC-notif-panel"] = true,
    ["end4pC-control"]     = true,
    ["end4pC-tray-menu"]   = true,
    ["end4pC-island-card"] = true,
}

local cache = {} -- popups ouverts alors que le special était masqué

hl.on("layer.opened", function(layer)
if not popups[layer.namespace] or not layer.monitor then return end
    cache[layer.namespace] = not layer.monitor.active_special_workspace
    end)

hl.on("layer.closed", function(layer)
if not popups[layer.namespace] or not cache[layer.namespace] then return end
    cache[layer.namespace] = nil

    local monitor = layer.monitor
    if not monitor then return end
        local workspace = monitor.active_workspace

        -- petit délai : on laisse Hyprland redonner le focus avant de vérifier
        hl.timer(function()
        local special = monitor.active_special_workspace
        if special and hl.get_active_monitor() == monitor and monitor.active_workspace == workspace then
            local name = (special.addressable_name or special.name):gsub("^special:", "")
            hl.dispatch(hl.dsp.workspace.toggle_special(name))
            end
            end, { type = "oneshot", timeout = 1 })
        end)
