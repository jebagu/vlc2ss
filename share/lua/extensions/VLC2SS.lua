-- VLC2SS Monitor Extension for VLC media player

local dlg = nil
local widgets = {}

local EXPLAINER =
    "VLC2SS is a native audio output module that receives decoded PCM from VLC " ..
    "and renders it into the Sonic Sphere signal path. This panel reads the " ..
    "local runtime state published by the native plugin; start playback with " ..
    "VLC2SS selected to see live status."

function descriptor()
    return {
        title = "VLC2SS Monitor",
        version = "0.1.0",
        author = "VLC2SS",
        shortdesc = "VLC2SS Monitor",
        description = "Shows the active VLC2SS renderer, backend, counters, and control registry state.",
        capabilities = { "menu", "input-listener", "playing-listener" }
    }
end

function activate()
    show_monitor()
end

function close()
    vlc.deactivate()
end

function deactivate()
    close_dialog()
end

function menu()
    return { "Open Monitor", "Refresh" }
end

function trigger_menu(id)
    if id == 1 or id == 2 then
        show_monitor()
    end
end

function input_changed()
    refresh_monitor()
end

function playing_changed()
    refresh_monitor()
end

local function safe_text(value)
    if value == nil or value == "" then
        return "-"
    end
    return tostring(value)
end

local function html_escape(value)
    value = safe_text(value)
    value = string.gsub(value, "&", "&amp;")
    value = string.gsub(value, "<", "&lt;")
    value = string.gsub(value, ">", "&gt;")
    return value
end

local function shell_quote(path)
    return "'" .. string.gsub(path, "'", "'\\''") .. "'"
end

local function path_exists(path)
    local f = vlc.io.open(path, "rb")
    if f == nil then
        return false
    end
    if f.close ~= nil then
        f:close()
    end
    return true
end

local function read_file(path)
    local f = vlc.io.open(path, "rb")
    if f == nil then
        return nil
    end
    local text = f:read("*all")
    if f.close ~= nil then
        f:close()
    end
    return text
end

local function parse_kv(text)
    local out = {}
    if text == nil then
        return out
    end
    for line in string.gmatch(text, "([^\r\n]+)") do
        local key, value = string.match(line, "^([^=]+)=(.*)$")
        if key ~= nil then
            out[key] = value
        end
    end
    return out
end

local function tmp_roots()
    local roots = {}
    local seen = {}
    local function add(path)
        if path ~= nil and path ~= "" and seen[path] ~= true then
            table.insert(roots, path)
            seen[path] = true
        end
    end
    add(os.getenv("TMPDIR"))
    add("/tmp")
    add("/var/tmp")
    return roots
end

local function first_matching_file(dir, suffix)
    local entries = vlc.io.readdir(dir)
    if entries == nil then
        return nil
    end
    table.sort(entries)
    for _, name in ipairs(entries) do
        if string.sub(name, -string.len(suffix)) == suffix then
            return dir .. "/" .. name
        end
    end
    return nil
end

local function find_registry_file(kind, suffix)
    for _, root in ipairs(tmp_roots()) do
        local dir = root .. "/vlc2ss/" .. kind
        local path = first_matching_file(dir, suffix)
        if path ~= nil then
            return path, dir
        end
    end
    return nil, nil
end

local function helper_paths()
    local paths = {}
    local datadir = nil
    if vlc.config ~= nil and vlc.config.datadir ~= nil then
        datadir = vlc.config.datadir()
    end
    if datadir ~= nil then
        local macos_dir = string.gsub(datadir, "/share$", "")
        table.insert(paths, macos_dir .. "/bin/vlc2ss-telemetry-dump")
    end
    table.insert(paths, "/Applications/VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump")
    return paths
end

local function parse_json_string(text, key)
    if text == nil then
        return nil
    end
    local value = string.match(text, '"' .. key .. '"%s*:%s*"(.-)"')
    if value == nil then
        return nil
    end
    value = string.gsub(value, '\\"', '"')
    value = string.gsub(value, "\\\\", "\\")
    return value
end

local function parse_json_number(text, key)
    if text == nil then
        return nil
    end
    local value = string.match(text, '"' .. key .. '"%s*:%s*([%-%d%.]+)')
    if value == nil then
        return nil
    end
    return value
end

local function telemetry_from_helper()
    if io == nil or io.popen == nil then
        return nil, "io.popen is unavailable"
    end

    for _, path in ipairs(helper_paths()) do
        if path_exists(path) then
            local cmd = shell_quote(path) .. " --json --once 2>/dev/null"
            local pipe = io.popen(cmd, "r")
            if pipe ~= nil then
                local out = pipe:read("*all")
                pipe:close()
                if out ~= nil and out ~= "" then
                    return {
                        helper = path,
                        status = parse_json_string(out, "status"),
                        provider_id = parse_json_string(out, "provider_id"),
                        pid = parse_json_number(out, "writer_pid"),
                        renderer_id = parse_json_string(out, "renderer_id"),
                        backend_name = parse_json_string(out, "backend_name"),
                        sample_rate = parse_json_number(out, "sample_rate"),
                        input_channel_count = parse_json_number(out, "input_channel_count"),
                        output_channel_count = parse_json_number(out, "output_channel_count"),
                        rendered_frames = parse_json_number(out, "rendered_frames"),
                        timing_report_count = parse_json_number(out, "timing_report_count"),
                        file_ring_overrun_count = parse_json_number(out, "file_ring_overrun_count"),
                        level_stats_drop_count = parse_json_number(out, "level_stats_drop_count"),
                        stream_generation = parse_json_number(out, "stream_generation"),
                        error = parse_json_string(out, "error")
                    }, nil
                end
            end
        end
    end

    return nil, "telemetry helper is not installed"
end

local function collect_state()
    local telemetry, telemetry_error = telemetry_from_helper()
    local provider_path, provider_dir = find_registry_file("vlc-providers", ".provider")
    local control_path, control_dir = find_registry_file("vlc-controls", ".control")
    local provider = parse_kv(read_file(provider_path))
    local control = parse_kv(read_file(control_path))

    local status = "No active VLC2SS provider"
    if telemetry ~= nil and telemetry.status == "active" then
        status = "Active"
    elseif provider_path ~= nil or control_path ~= nil then
        status = "Registry present"
    elseif telemetry ~= nil and telemetry.status ~= nil then
        status = telemetry.status
    end

    return {
        status = status,
        telemetry = telemetry or {},
        telemetry_error = telemetry_error,
        provider = provider,
        control = control,
        provider_path = provider_path,
        provider_dir = provider_dir,
        control_path = control_path,
        control_dir = control_dir
    }
end

local function value_from(state, key, fallback)
    local t = state.telemetry or {}
    local c = state.control or {}
    local p = state.provider or {}
    return t[key] or c[key] or p[key] or fallback
end

local function add_row(label, value, row)
    dlg:add_label(label, 1, row, 1, 1)
    dlg:add_label(html_escape(value), 2, row, 3, 1)
end

local function add_state_rows(state)
    add_row("Status", state.status, 3)
    add_row("Provider", value_from(state, "provider_id", "-"), 4)
    add_row("PID", value_from(state, "pid", "-"), 5)
    add_row("Renderer", value_from(state, "renderer_id", state.control.active_renderer_id), 6)
    add_row("Requested mode", state.control.requested_renderer_mode, 7)
    add_row("Restart required", state.control.restart_required, 8)
    add_row("Backend", value_from(state, "backend_name", "-"), 9)
    add_row("Input", (safe_text(state.telemetry.input_channel_count) .. " ch @ " ..
            safe_text(state.telemetry.sample_rate) .. " Hz"), 10)
    add_row("Output", safe_text(state.telemetry.output_channel_count) .. " ch", 11)
    add_row("Rendered frames", state.telemetry.rendered_frames, 12)
    add_row("Timing reports", state.telemetry.timing_report_count, 13)
    add_row("File overruns", state.telemetry.file_ring_overrun_count, 14)
    add_row("Telemetry drops", state.telemetry.level_stats_drop_count, 15)
    add_row("Native telemetry", value_from(state, "shm_name", state.telemetry_error), 16)
    add_row("Control socket", state.control.socket_path, 17)
    add_row("Provider registry", state.provider_path or state.provider_dir or "-", 18)
    add_row("Control registry", state.control_path or state.control_dir or "-", 19)
end

function close_dialog()
    if dlg ~= nil then
        dlg:hide()
    end
    dlg = nil
    widgets = {}
end

function show_monitor()
    close_dialog()
    local state = collect_state()
    dlg = vlc.dialog("VLC2SS Monitor")
    widgets.explainer = dlg:add_html("<b>VLC2SS Monitor</b><br>" ..
        html_escape(EXPLAINER), 1, 1, 4, 1)
    dlg:add_label(" ", 1, 2, 4, 1)
    add_state_rows(state)
    dlg:add_button("Refresh", refresh_monitor, 1, 20, 1, 1)
    dlg:add_button("Close", close, 4, 20, 1, 1)
    dlg:update()
end

function refresh_monitor()
    if dlg ~= nil then
        show_monitor()
    end
end
