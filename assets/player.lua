-- The player screen: an info bar and a settings menu on the right. Works with the arrow keys, Enter and Esc only.
local mp, utils = require 'mp', require 'mp.utils'
local store_path, language = mp.get_opt('app-settings'), mp.get_opt('app-language')
local overlay = mp.create_osd_overlay('ass-events')
overlay.res_x, overlay.res_y = 1920, 1080
overlay.z = 10

local INK, PAPER, MUTED, PANEL, ACCENT = '332A0E', 'EEF6F3', 'C0BA9D', '332A0E', '30C2F2'  -- ASS colours are BGR
local live, guide = false, ''
local saved = { fit = 1, sub_scale = 1, sub_pos = 100, passthrough = false, night = false }

local function load_settings()
    local file = store_path and io.open(store_path, 'r')
    if not file then return end
    local data = utils.parse_json(file:read('*a') or '')
    file:close()
    for key, default in pairs(saved) do
        if type(data) == 'table' and type(data[key]) == type(default) then saved[key] = data[key] end
    end
end
local function save_settings()
    local file = store_path and io.open(store_path, 'w')
    if file then file:write(utils.format_json(saved)) file:close() end
end

-- Picture size: name, panscan, keepaspect, aspect ratio
local FITS = {
    { 'Fit', 0, true, '-1' }, { 'Fill and crop', 1, true, '-1' }, { 'Stretch', 0, false, '-1' },
    { 'Force 16:9', 0, true, '16:9' }, { 'Force 4:3', 0, true, '4:3' }, { 'Force 21:9', 0, true, '64:27' },
}
local function apply_fit()
    local fit = FITS[saved.fit] or FITS[1]
    mp.set_property_number('panscan', fit[2])
    mp.set_property_bool('keepaspect', fit[3])
    mp.set_property('video-aspect-override', fit[4])
end
local function apply_passthrough()
    -- Bluetooth cannot carry compressed audio, so it is always decoded there.
    local bluetooth = (mp.get_property('audio-device', '') .. mp.get_property('current-ao', '')):lower():find('bluetooth')
    local on = saved.passthrough and not saved.night and not bluetooth  -- night mode needs decoded audio
    mp.set_property('audio-spdif', on and 'ac3,eac3' or '')
    mp.set_property_bool('audio-exclusive', on)
end
local function apply_night()
    apply_passthrough()
    mp.commandv('af', saved.night and 'add' or 'remove', '@night:lavfi=[dynaudnorm=f=250:g=15:p=0.7]')
end
local function apply_all()
    apply_fit()
    mp.set_property_number('sub-scale', saved.sub_scale)
    mp.set_property_number('sub-pos', saved.sub_pos)
    apply_passthrough()
    if saved.night then apply_night() end
end

local LANGUAGES = { tr = 'Turkish', tur = 'Turkish', en = 'English', eng = 'English', de = 'German', ger = 'German', deu = 'German', fr = 'French',
    fre = 'French', fra = 'French', es = 'Spanish', spa = 'Spanish', it = 'Italian', ita = 'Italian', ar = 'Arabic', ara = 'Arabic',
    ru = 'Russian', rus = 'Russian', nl = 'Dutch', dut = 'Dutch', nld = 'Dutch', pt = 'Portuguese', por = 'Portuguese', pl = 'Polish', pol = 'Polish' }
local function track_name(track)
    local parts = { LANGUAGES[track.lang or ''] or track.lang or ('Track ' .. track.id) }
    if track.type == 'audio' then
        parts[#parts + 1] = (track.codec or ''):upper() .. (track['demux-channel-count'] and ' ' .. track['demux-channel-count'] .. 'ch' or '')
    end
    if track.title and track.title ~= '' then parts[#parts + 1] = track.title end
    if track.forced then parts[#parts + 1] = 'forced' end
    return table.concat(parts, ', ')
end
local function tracks(kind)
    local list = {}
    for _, track in ipairs(mp.get_property_native('track-list', {})) do
        if track.type == kind then list[#list + 1] = track end
    end
    return list
end
local function current_track(kind, property, none)
    local id = mp.get_property_number(property)
    for _, track in ipairs(tracks(kind)) do if track.id == id then return track_name(track) end end
    return none
end
local function choose_track(kind, property, with_off)
    local items = {}
    if with_off then items[1] = { name = 'Off', on = not mp.get_property_number(property), pick = function() mp.set_property(property, 'no') end } end
    for _, track in ipairs(tracks(kind)) do
        items[#items + 1] = { name = track_name(track), on = track.selected, pick = function() mp.set_property_number(property, track.id) end }
    end
    return items
end
local function number(property, step, low, high, format, key)
    return {
        value = function() return format(mp.get_property_number(property, 0)) end,
        change = function(direction)
            local v = math.max(low, math.min(high, mp.get_property_number(property, 0) + direction * step))
            v = math.floor(v / step + 0.5) * step
            mp.set_property_number(property, v)
            if key then saved[key] = v save_settings() end
        end }
end
local function row(name, item) item.name = name return item end
local function toggle(name, key, apply)
    local function change() saved[key] = not saved[key] save_settings() apply() end
    return { name = name, value = function() return saved[key] and 'On' or 'Off' end, change = change }
end
local function ms(v) return string.format('%+d ms', math.floor(v * 1000 + 0.5)) end
local function percent(v) return string.format('%d%%', math.floor(v * 100 + 0.5)) end

local menu, stack, selected = nil, {}, 1
local typing = false  -- hides the panel while a name is typed, or it would cover the text
local draw, back, bind_keys, unbind_keys

-- Subtitles from the internet, only when the user asks: Cinemeta matches the name to a film and the files come from OpenSubtitles.
local function curl(url, done, file)
    local args = { os.getenv('SystemRoot') .. '\\System32\\curl.exe', '-sL', '--fail', '--proto', '=https', '--max-time', '20', '--max-filesize', '8000000', '--url', url }
    if file then for _, a in ipairs({ '--create-dirs', '-o', file }) do args[#args + 1] = a end end
    mp.command_native_async({ name = 'subprocess', args = args, capture_stdout = true, playback_only = false }, function(ok, result)
        done(ok and result.status == 0 and result.stdout or nil)
    end)
end
local function url_encode(s) return (s:gsub('[^%w%-_%.~]', function(c) return string.format('%%%02X', c:byte()) end)) end
-- "4K-UK - Name (2010) (US)  S1 E2" -> Name, 2010, 1, 2
local function parse_title(title)
    local season, episode = title:match('  S(%d+) E(%d+)$')
    title = title:gsub('  S%d+ E%d+$', '')
    local year = title:match('[%(%[]([12][09]%d%d)[%)%]]') or title:match('%s%-%s([12][09]%d%d)')
    title = title:gsub('^%s*|?[%u%d%+%-]+|%s*', ''):gsub('^%s*[%u%d%+%-]+%s+[%-|:]%s+', '')
    title = title:gsub('%b()', ''):gsub('%b[]', ''):gsub('%s%-%s[12][09]%d%d.*$', ''):gsub('^%s+', ''):gsub('%s+$', ''):gsub('%s+', ' ')
    return title, tonumber(year), season, episode
end
local function subtitle_file()
    local hash = 5381
    for c in mp.get_property('media-title', ''):gmatch('.') do hash = (hash * 33 + c:byte()) % 4294967296 end
    return (store_path or ''):gsub('[^/\\]*$', '') .. string.format('subtitles/%08x.srt', hash)
end
local downloaded  -- track number of the downloaded subtitle; a new one replaces it
local function add_subtitle(name, lang)
    local old = downloaded
    if not mp.commandv('sub-add', subtitle_file(), 'select', name, lang) then return false end
    downloaded = mp.get_property_number('sid')
    if old then mp.commandv('sub-remove', old) end
    return true
end
local function find_subtitles()
    local items = {}
    local title, year, season, episode = parse_title(mp.get_property('media-title', ''))
    local kind, playing = season and 'series' or 'movie', mp.get_property('media-title')
    local films, film, active, request = {}, nil, nil, 0
    local list_films
    local function fill(new)
        for i = #items, 1, -1 do items[i] = nil end
        for i, item in ipairs(new) do items[i] = item end
        if menu and menu.items == items then selected = math.min(2, #items) draw() end
    end
    local function show(text, rows)
        local new = { { name = season and 'Series' or 'Film', value = function() return film and film.name or 'Choose' end, open = function() return list_films() end } }
        if text then new[2] = { name = text } end
        for _, r in ipairs(rows or {}) do new[#new + 1] = r end
        fill(new)
    end
    -- Drops an answer that comes after another film or search was started.
    local function get(url, done)
        request = request + 1
        local mine = request
        curl(url, function(body)
            if mine == request and playing == mp.get_property('media-title') then done(body and utils.parse_json(body)) end
        end)
    end
    local function load_film()
        show('Looking for subtitles')
        get('https://opensubtitles-v3.strem.io/subtitles/' .. kind .. '/' .. film.id .. (season and ':' .. season .. ':' .. episode or '') .. '.json', function(data)
            if type(data) ~= 'table' then return show('The subtitle site did not respond') end
            local fps, found = mp.get_property_number('container-fps', 0), {}
            for i, s in ipairs(data.subtitles or {}) do
                if type(s.url) == 'string' and s.url:find('^https://') then
                    -- The language of Windows, English, the rest; the same frame rate first in each, because its timing fits.
                    local rank = s.lang == language and 0 or s.lang == 'eng' and 2 or 4
                    if math.abs((tonumber(s.fpsMilli) or 0) / 1000 - fps) > 0.03 then rank = rank + 1 end
                    found[#found + 1] = { s = s, rank = rank, i = i }
                end
            end
            table.sort(found, function(a, b)
                if a.rank ~= b.rank then return a.rank < b.rank end
                if a.rank > 3 and a.s.lang ~= b.s.lang then return tostring(a.s.lang) < tostring(b.s.lang) end
                return a.i < b.i
            end)
            local rows = {}
            for i, f in ipairs(found) do
                local s, r = f.s, { keep = true }
                local release = tostring(s.movieReleaseName or s.subtitleFileName or 'Subtitle ' .. i)
                r.name = tostring(s.lang or ''):upper() .. '  ' .. release
                r.pick = function()
                    mp.osd_message('Loading the subtitle', 20)
                    curl(s.url, function(body)
                        if playing ~= mp.get_property('media-title') then return end
                        if body and add_subtitle(release, s.lang or 'und') then
                            if active then active.on = false end
                            active, r.on = r, true
                            mp.osd_message('Subtitle loaded', 2)
                        else mp.osd_message('This subtitle could not be loaded. Try another one.', 4) end
                        draw()
                    end, subtitle_file())
                end
                rows[i] = r
            end
            show(#rows == 0 and 'No subtitles for this title' or nil, rows)
        end)
    end
    local function search(name, wanted)
        film = nil
        show('Searching')
        get('https://v3-cinemeta.strem.io/catalog/' .. kind .. '/top/search=' .. url_encode(name) .. '.json', function(data)
            if type(data) ~= 'table' then return show('The film site did not respond') end
            films = data.metas or {}
            film = films[1]
            for i = #films, 1, -1 do
                local y = tonumber(tostring(films[i].releaseInfo or ''):match('%d%d%d%d'))
                if wanted and y and math.abs(y - wanted) <= 1 then film = films[i] end
            end
            if film then load_film() else show('Not found. Choose above to type the name.') end
        end)
    end
    list_films = function()
        local rows = { { name = 'Type the name', pick = function()
            local input = require 'mp.input'
            unbind_keys()
            typing = true
            input.get({ prompt = (season and 'Series' or 'Film') .. ' name, then Enter:',
                submit = function(text) input.terminate() if text:find('%S') then title = text search(text) end end,
                closed = function() typing = false if menu then bind_keys() end draw() end })
        end } }
        for _, f in ipairs(films) do
            rows[#rows + 1] = { name = f.name .. (f.releaseInfo and ' (' .. f.releaseInfo .. ')' or ''), on = f == film, pick = function() film = f load_film() end }
        end
        return rows
    end
    search(title, year)
    return items
end

local function main_menu()
    local items = {
        { name = 'Subtitles', value = function() return current_track('sub', 'sid', 'Off') end, open = function() return choose_track('sub', 'sid', true) end },
        row('Subtitle size', number('sub-scale', 0.1, 0.5, 3, percent, 'sub_scale')),
        row('Subtitle position', number('sub-pos', 5, 20, 100, function(v) return v >= 100 and 'Bottom' or (100 - v) .. '% up' end, 'sub_pos')),
        row('Subtitle timing', number('sub-delay', 0.1, -60, 60, ms)),
        { name = 'Audio track', value = function() return current_track('audio', 'aid', 'None') end, open = function() return choose_track('audio', 'aid') end },
        row('Audio timing', number('audio-delay', 0.05, -10, 10, ms)),
        { name = 'Audio output', value = function()
            local id = mp.get_property('audio-device')
            for _, d in ipairs(mp.get_property_native('audio-device-list', {})) do if d.name == id then return d.name == 'auto' and 'Automatic' or d.description end end
            return 'Automatic'
        end, open = function()
            local items = {}
            for _, d in ipairs(mp.get_property_native('audio-device-list', {})) do
                if d.name == 'auto' or d.name:find('^wasapi/') then
                    items[#items + 1] = { name = d.name == 'auto' and 'Automatic' or d.description, on = d.name == mp.get_property('audio-device'),
                        pick = function() mp.set_property('audio-device', d.name) apply_passthrough() end }
                end
            end
            return items
        end },
        toggle('Dolby passthrough', 'passthrough', apply_passthrough),
        toggle('Night mode', 'night', apply_night),
        { name = 'Picture', value = function() return (FITS[saved.fit] or FITS[1])[1] end, change = function(direction)
            saved.fit = (saved.fit - 1 + direction) % #FITS + 1 save_settings() apply_fit()
        end },
        row('Zoom', number('video-zoom', 0.05, -1, 1, function(v) return percent(2 ^ v) end)),
        { name = 'Deinterlace', value = function() return mp.get_property('deinterlace') == 'no' and 'Off' or 'On' end,
            change = function() mp.set_property('deinterlace', mp.get_property('deinterlace') == 'no' and 'yes' or 'no') end },
    }
    if not live then table.insert(items, 2, { name = 'Find subtitles online', open = find_subtitles }) end
    if not live then table.insert(items, 11, row('Speed', number('speed', 0.25, 0.5, 2, function(v) return string.format('%.2fx', v) end))) end
    return items
end

local bar_until = 0
local function escape(text) return (tostring(text):gsub('\\', '\\\239\187\191'):gsub('{', '\\{'):gsub('\n', ' ')) end
local function short(text, limit)
    local count, i = 0, 1
    while i <= #text do
        count = count + 1
        if count > limit then return text:sub(1, i - 1) .. '…' end
        local byte = text:byte(i)
        i = i + (byte < 128 and 1 or byte < 224 and 2 or byte < 240 and 3 or 4)
    end
    return text
end
local function box(x, y, w, h, color, alpha)
    return string.format('{\\an7\\pos(%d,%d)\\bord0\\shad0\\1c&H%s&\\1a&H%s&\\p1}m 0 0 l %d 0 %d %d 0 %d{\\p0}', x, y, color, alpha or '00', w, w, h, h)
end
local function label(x, y, size, color, text, align, bold)
    return string.format('{\\an%d\\pos(%d,%d)\\bord0\\shad0\\fnBahnschrift\\fs%d\\b%d\\1c&H%s&\\q2}%s', align or 4, x, y, size, bold and 1 or 0, color, escape(text))
end
local function clock(seconds)
    seconds = math.max(0, math.floor(seconds or 0))
    local h, m, s = math.floor(seconds / 3600), math.floor(seconds / 60) % 60, seconds % 60
    return h > 0 and string.format('%d:%02d:%02d', h, m, s) or string.format('%d:%02d', m, s)
end
local function badges()
    local list, p = {}, mp.get_property_native('video-params') or {}
    local w = p.w or 0
    if w >= 7000 then list[1] = '8K' elseif w >= 3000 then list[1] = '4K' elseif w >= 1800 then list[1] = '1080p' elseif w >= 1200 then list[1] = '720p' elseif w > 0 then list[1] = 'SD' end
    if p.colormatrix == 'dolbyvision' then list[#list + 1] = 'Dolby Vision' elseif p.gamma == 'pq' then list[#list + 1] = 'HDR10' elseif p.gamma == 'hlg' then list[#list + 1] = 'HLG' end
    local audio = mp.get_property('audio-codec-name')
    if audio then
        local names = { ac3 = 'Dolby Digital', eac3 = 'Dolby Digital Plus', truehd = 'Dolby TrueHD', dts = 'DTS' }
        local direct = (mp.get_property('audio-out-params/format') or ''):find('spdif')
        list[#list + 1] = (names[audio] or audio:upper()) .. (direct and ' passthrough' or '')
    end
    return table.concat(list, '   ')
end

draw = function()
    local out = {}
    if typing then overlay.data = '' overlay:update() return end
    if menu or mp.get_time() < bar_until or (mp.get_property_bool('pause') and not live) then
        out[#out + 1] = box(0, 860, 1920, 220, PANEL, '28')
        out[#out + 1] = label(64, 912, 46, PAPER, short(mp.get_property('media-title', ''), menu and 44 or 62), 4, true)
        out[#out + 1] = label(64, 1020, 30, MUTED, badges())
        if not menu then out[#out + 1] = label(1856, 1020, 30, MUTED, 'Enter for subtitles, audio and picture', 6) end
        if live then out[#out + 1] = label(64, 966, 34, PAPER, short(guide, menu and 62 or 100)) end
        local length = mp.get_property_number('duration', 0)
        if not live and length > 0 then
            local position, width = mp.get_property_number('time-pos', 0), menu and 1100 or 1792
            out[#out + 1] = box(64, 962, width, 8, '574A1E')
            out[#out + 1] = box(64, 962, math.floor(width * math.min(1, position / length)), 8, ACCENT)
            if not menu then out[#out + 1] = label(1856, 912, 34, PAPER, (mp.get_property_bool('pause') and 'Paused  ' or '') .. clock(position) .. ' / ' .. clock(length), 6) end
        end
    end
    if menu then
        local height, visible = 74, 12
        local first = math.max(1, math.min(selected - math.floor(visible / 2), #menu.items - visible + 1))
        out[#out + 1] = box(1220, 0, 700, 1080, PANEL, '10')
        out[#out + 1] = label(1268, 72, 50, PAPER, menu.title, 4, true)
        for i = first, math.min(#menu.items, first + visible - 1) do
            local item, y = menu.items[i], 124 + (i - first) * height
            local here = i == selected
            if here then out[#out + 1] = box(1244, y, 652, height - 6, ACCENT) end
            local ink = here and INK or PAPER
            out[#out + 1] = label(1268, y + 34, 32, ink, short(item.name, item.value and 24 or item.on and 32 or 44), 4, here or item.on)
            local value = item.value and item.value() or item.on and 'Selected' or nil
            if value then out[#out + 1] = label(1872, y + 34, 28, here and INK or MUTED, short(value, 22), 6) end
        end
        out[#out + 1] = label(1268, 1050, 26, MUTED, menu.root and 'Left and right change a setting. Esc closes.' or 'Enter selects. Esc goes back.')
    end
    overlay.data = table.concat(out, '\n')
    overlay:update()
end

local close
local function open(title, items, root)
    menu, selected = { title = title, items = items, root = root }, 1
    for i, item in ipairs(items) do if item.on then selected = i end end
    draw()
end
back = function()
    local previous = table.remove(stack)
    if previous then menu, selected = previous.menu, previous.selected draw() else close() end
end
local function change(direction)
    local item = menu.items[selected]
    if item and item.change then item.change(direction) draw() end
end
local function enter()
    local item = menu.items[selected]
    if not item then return end
    if item.open then
        stack[#stack + 1] = { menu = menu, selected = selected }
        open(item.name, item.open())
        if #menu.items == 0 then menu.items[1] = { name = 'Nothing available', pick = function() end } draw() end
    elseif item.pick then item.pick() if not item.keep then back() end
    elseif item.change then change(1) end
end
local function move(delta) selected = (selected - 1 + delta) % #menu.items + 1 draw() end
local MENU_KEYS = {
    UP = function() move(-1) end, DOWN = function() move(1) end, LEFT = function() change(-1) end, RIGHT = function() change(1) end,
    ENTER = enter, KP_ENTER = enter, SPACE = enter, ESC = back, BS = back, m = function() close() end,
}
bind_keys = function()
    for key, action in pairs(MENU_KEYS) do mp.add_forced_key_binding(key, 'app-' .. key, action, { repeatable = true }) end
end
unbind_keys = function()
    for key in pairs(MENU_KEYS) do mp.remove_key_binding('app-' .. key) end
end
close = function()
    menu, stack = nil, {}
    unbind_keys()
    draw()
end
mp.register_script_message('app-menu', function()
    if menu then return end
    bind_keys()
    open('Playback', main_menu(), true)
end)
mp.register_script_message('app-live', function(value) live = value == 'yes' end)
mp.register_script_message('app-guide', function(value) guide = value end)

local function show_bar(seconds) bar_until = mp.get_time() + (seconds or 4) draw() end
mp.register_event('file-loaded', function()
    apply_fit() show_bar(6)
    downloaded = nil
    -- Bring back the subtitle that was downloaded for this film before.
    if not live and utils.file_info(subtitle_file()) then add_subtitle('Downloaded', 'und') end
end)
mp.register_event('seek', function() if not live then show_bar(3) end end)
mp.observe_property('pause', 'bool', function() draw() end)
mp.add_periodic_timer(0.5, function()
    if menu or overlay.data ~= '' then draw() end
end)
load_settings()
apply_all()
