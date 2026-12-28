-- AOE MULTIVIEW - chuyen canh 1 man game -> 4 man game + 4 camera (kieu vMix)
-- Cai dat: OBS > Tools > Scripts > (+) > chon file nay.
--
-- Cach hoat dong: khi bam phim tat, scene 4 man duoc xep sao cho game dang xem nam
-- dung vi tri cu, cat sang scene do (mat thuong khong thay), roi moi chay hieu ung.
-- Chieu ve lam nguoc lai. Moi thao tac len scene deu nam trong script_tick, tuc la
-- cung luong voi render, nen khong bao gio lo khung hinh xep do dang.

local obs = obslua

local FULL_ASPECT = 16 / 9
local N_PLAYER = 4
local N_SLOT = 8 -- 1..4: game cua nguoi choi 1..4, 5..8: camera cua nguoi choi 1..4
local TAG = "aoe_multiview_slot"
local HIDDEN_X = -20000
local SETTLE_TIME = 0.25 -- cho lenh Cut hoan tat roi moi tra lai transition cu

local cfg = nil
local script_settings = nil
local hotkeys = {}
local requests = {} -- phim tat/nut bam chi ghi yeu cau, script_tick moi xu ly

local order = { 1, 2, 3, 4 } -- order[vi tri] = nguoi choi; vi tri 1 la man chinh
local cur = {}               -- cur[slot] = khung dang hien thi khi hieu ung dang chay
local anim = nil             -- { phase, time, tracks, goal }
local expanded = false       -- game chinh dang phong to ngay trong scene 4 man
local prev_scene = nil
local entry_main = nil           -- game chinh luc vua vao scene 4 man
local settle = nil           -- { time, transition, reset }

local function log(msg) obs.script_log(obs.LOG_INFO, msg) end
local function warn(msg) obs.script_log(obs.LOG_WARNING, msg) end

---------------------------------------------------------------------------
-- Hinh hoc
---------------------------------------------------------------------------

local function canvas_size()
  local ovi = obs.obs_video_info()
  if obs.obs_get_video_info(ovi) and ovi.base_width > 0 then
    return ovi.base_width, ovi.base_height
  end
  return 1920, 1080
end

local function rect(x, y, w, h, crop)
  return { x = x, y = y, w = w, h = h, crop = crop or { 0, 0, 0, 0 } }
end

-- Tra ve 8 khung theo VI TRI: 1 = man chinh, 2..4 = man phu, 5..8 = camera
local function layout_rects()
  local W, H = canvas_size()
  local m, g = cfg.margin, cfg.gap
  local inner_w = W - 2 * m

  -- Chieu cao man chinh sao cho man chinh + cot 3 man phu (deu 16:9) vua khit be ngang
  local main_h = (inner_w - g + FULL_ASPECT * 2 * g / 3) / (FULL_ASPECT * 4 / 3)
  main_h = math.min(main_h, H - 2 * m - g - 0.12 * H)
  local main_w = main_h * FULL_ASPECT
  local side_w = inner_w - g - main_w
  local side_h = (main_h - 2 * g) / 3
  local left = cfg.layout == "left"
  local main_x = left and (m + side_w + g) or m
  local side_x = left and m or (m + main_w + g)

  local out = { rect(main_x, m, main_w, main_h) }
  for i = 0, 2 do
    out[#out + 1] = rect(side_x, m + i * (side_h + g), side_w, side_h)
  end
  local cam_w = (inner_w - 3 * g) / 4
  local cam_y = m + main_h + g
  for i = 0, 3 do
    out[#out + 1] = rect(m + i * (cam_w + g), cam_y, cam_w, H - m - cam_y)
  end

  if cfg.layout == "custom" then
    for i = 1, N_SLOT do
      local c = cfg.custom[i]
      -- luu theo ti le canvas nen doi do phan giai van dung
      if c then out[i] = rect(c[1] * W, c[2] * H, c[3] * W, c[4] * H) end
    end
  end
  return out
end

-- Vi tri cat giau cua mot khung truoc khi bay vao / sau khi bay ra
local function away_rect(r, is_cam)
  local W, H = canvas_size()
  if cfg.entry == "zoom" then
    return rect(r.x + r.w / 2, r.y + r.h / 2, 0, 0)
  end
  local k = cfg.entry == "both" and 0.35 or 1
  local w, h = r.w * k, r.h * k
  if is_cam then
    return rect(r.x + (r.w - w) / 2, H + 10, w, h)
  end
  local x = (r.x + r.w / 2 < W / 2) and (-w - 10) or (W + 10)
  return rect(x, r.y + (r.h - h) / 2, w, h)
end

local easing = {
  smooth = function(t)
    if t < 0.5 then return 4 * t * t * t end
    return 1 - (-2 * t + 2) ^ 3 / 2
  end,
  out = function(t) return 1 - (1 - t) ^ 4 end,
  back = function(t)
    local c = 1.15
    return 1 + (c + 1) * (t - 1) ^ 3 + c * (t - 1) ^ 2
  end,
  linear = function(t) return t end,
}

local function mix(a, b, k)
  local r = rect(a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k,
    a.w + (b.w - a.w) * k, a.h + (b.h - a.h) * k)
  local c = math.max(0, math.min(1, k))
  for i = 1, 4 do r.crop[i] = a.crop[i] + (b.crop[i] - a.crop[i]) * c end
  return r
end

---------------------------------------------------------------------------
-- Scene va scene item
---------------------------------------------------------------------------

local function slot_source(slot)
  if slot <= N_PLAYER then return cfg.game[slot] end
  return cfg.cam[slot - N_PLAYER]
end

-- Tu tinh khung thay vi doc obs_sceneitem_get_box_transform: ma tran do chi duoc OBS cap nhat
-- khi scene da tung hien thi, nen voi scene chua mo no con bang 0.
local function item_rect(item)
  local info = obs.obs_transform_info()
  obs.obs_sceneitem_get_info2(item, info)
  local c = obs.obs_sceneitem_crop()
  obs.obs_sceneitem_get_crop(item, c)
  local src = obs.obs_sceneitem_get_source(item)
  local sw, sh = obs.obs_source_get_width(src), obs.obs_source_get_height(src)
  local crop = { c.left, c.top, c.right, c.bottom }
  local w, h
  if info.bounds_type ~= obs.OBS_BOUNDS_NONE then
    w, h = info.bounds.x, info.bounds.y
  elseif sw == 0 or sh == 0 then
    -- luong chua co hinh (mat ket noi): coi nhu dang chiem ca man hinh, tru cac manh cat
    if c.left + c.top + c.right + c.bottom > 0 then return rect(0, 0, 0, 0) end
    local W, H = canvas_size()
    return rect(0, 0, W, H)
  else
    w = (sw - c.left - c.right) * math.abs(info.scale.x)
    h = (sh - c.top - c.bottom) * math.abs(info.scale.y)
  end
  local x, y = info.pos.x, info.pos.y
  local align = info.alignment
  if bit.band(align, 2) ~= 0 then x = x - w elseif bit.band(align, 1) == 0 then x = x - w / 2 end
  if bit.band(align, 8) ~= 0 then y = y - h elseif bit.band(align, 4) == 0 then y = y - h / 2 end
  return rect(x, y, w, h, crop)
end

local function get_tag(item)
  local ps = obs.obs_sceneitem_get_private_settings(item)
  local tag = obs.obs_data_get_int(ps, TAG)
  obs.obs_data_release(ps)
  return tag
end

local function set_tag(item, slot)
  local ps = obs.obs_sceneitem_get_private_settings(item)
  obs.obs_data_set_int(ps, TAG, slot)
  obs.obs_data_release(ps)
end

local function item_name(item)
  return obs.obs_source_get_name(obs.obs_sceneitem_get_source(item))
end

-- Goi fn(items, map) voi map[slot] = scene item; tu giai phong danh sach sau khi xong
local function with_items(scene, fn)
  local items = obs.obs_scene_enum_items(scene)
  if items == nil then return end
  local map, used = {}, {}
  for i, it in ipairs(items) do
    local tag = get_tag(it)
    if tag >= 1 and tag <= N_SLOT and not map[tag] and item_name(it) == slot_source(tag) then
      map[tag], used[i] = it, true
    end
  end
  for slot = 1, N_SLOT do
    local name = slot_source(slot)
    if not map[slot] and name ~= "" then
      for i, it in ipairs(items) do
        if not used[i] and item_name(it) == name then
          map[slot], used[i] = it, true
          break
        end
      end
    end
  end
  fn(items, map)
  obs.sceneitem_list_release(items)
end

local tinfo = nil
local function place(item, r, is_cam)
  local fit = is_cam and cfg.cam_fit or cfg.game_fit
  local w, h, x = r.w, r.h, r.x
  if w < 2 or h < 2 then w, h, x = 2, 2, HIDDEN_X end

  tinfo = tinfo or obs.obs_transform_info()
  tinfo.pos.x, tinfo.pos.y = x, r.y
  tinfo.rot = 0
  tinfo.scale.x, tinfo.scale.y = 1, 1
  tinfo.alignment = 5 -- goc tren ben trai
  tinfo.bounds_alignment = 0
  tinfo.bounds.x, tinfo.bounds.y = w, h
  tinfo.crop_to_bounds = fit == "fill"
  if fit == "fill" then
    tinfo.bounds_type = obs.OBS_BOUNDS_SCALE_OUTER
  elseif fit == "stretch" then
    tinfo.bounds_type = obs.OBS_BOUNDS_STRETCH
  else
    tinfo.bounds_type = obs.OBS_BOUNDS_SCALE_INNER
  end

  local c = obs.obs_sceneitem_crop()
  c.left, c.top = math.floor(r.crop[1] + 0.5), math.floor(r.crop[2] + 0.5)
  c.right, c.bottom = math.floor(r.crop[3] + 0.5), math.floor(r.crop[4] + 0.5)

  obs.obs_sceneitem_defer_update_begin(item)
  obs.obs_sceneitem_set_info2(item, tinfo)
  obs.obs_sceneitem_set_crop(item, c)
  obs.obs_sceneitem_defer_update_end(item)
end

-- Xep lop. Chi hoan doi cho cac o cua plugin, giu nguyen khung/logo/nen nguoi dung tu them.
local function restack(items, map, top_player, top_over_cams)
  local ranked = {}
  for pos = N_PLAYER, 1, -1 do
    if order[pos] ~= top_player then ranked[#ranked + 1] = order[pos] end
  end
  if not top_over_cams then ranked[#ranked + 1] = top_player end
  for i = N_PLAYER + 1, N_SLOT do ranked[#ranked + 1] = i end
  if top_over_cams then ranked[#ranked + 1] = top_player end

  local slot_of = {}
  for i, it in ipairs(items) do
    for slot, mapped in pairs(map) do
      if mapped == it then slot_of[i] = slot end
    end
  end
  local queue, changed = {}, false
  for _, slot in ipairs(ranked) do
    if map[slot] then queue[#queue + 1] = slot end
  end
  local desired, q = {}, 1
  for i, it in ipairs(items) do
    if slot_of[i] then
      desired[i] = map[queue[q]]
      if queue[q] ~= slot_of[i] then changed = true end
      q = q + 1
    else
      desired[i] = it
    end
  end
  if changed then
    for i, it in ipairs(desired) do obs.obs_sceneitem_set_order_position(it, i - 1) end
  end
end

-- Scene dang phat. O Studio Mode day co the la ban sao rieng cua scene goc.
local function with_program(fn)
  local out = obs.obs_get_output_source(0)
  if out == nil then return nil end
  local src = out
  if obs.obs_source_get_type(out) == obs.OBS_SOURCE_TYPE_TRANSITION then
    src = obs.obs_transition_get_active_source(out)
    obs.obs_source_release(out)
  end
  if src == nil then return nil end
  local result = fn(src)
  obs.obs_source_release(src)
  return result
end

local function program_name()
  return with_program(function(src) return obs.obs_source_get_name(src) end)
end

-- Goi fn(scene) cho scene 4 man, va ca ban sao dang phat neu co (Studio Mode)
local function each_target(fn)
  local src = obs.obs_get_source_by_name(cfg.scene)
  if src == nil then return false end
  local scene = obs.obs_scene_from_source(src)
  if scene ~= nil then
    fn(scene)
    with_program(function(prog)
      if prog ~= src and obs.obs_source_get_name(prog) == cfg.scene then
        local copy = obs.obs_scene_from_source(prog)
        if copy ~= nil then fn(copy) end
      end
    end)
  end
  obs.obs_source_release(src)
  return scene ~= nil
end

local function apply(rects)
  each_target(function(scene)
    with_items(scene, function(_, map)
      for slot, item in pairs(map) do
        if rects[slot] then place(item, rects[slot], slot > N_PLAYER) end
      end
    end)
  end)
end

local function restack_all(top_player, top_over_cams)
  each_target(function(scene)
    with_items(scene, function(items, map) restack(items, map, top_player, top_over_cams) end)
  end)
end

-- Tim khung lon nhat cua tung source trong mot scene, ke ca trong group / scene long nhau
local function scan(scene, ox, oy, sx, sy, names, found, depth)
  local items = obs.obs_scene_enum_items(scene)
  if items == nil then return end
  for _, it in ipairs(items) do
    if obs.obs_sceneitem_visible(it) then
      local src = obs.obs_sceneitem_get_source(it)
      local name = obs.obs_source_get_name(src)
      local r = item_rect(it)
      r.x, r.y, r.w, r.h = ox + r.x * sx, oy + r.y * sy, r.w * sx, r.h * sy
      if r.w > 1 and r.h > 1 then
        if names[name] then
          local old = found[name]
          if not old or r.w * r.h > old.w * old.h then found[name] = r end
        elseif depth < 3 then
          local inner = obs.obs_scene_from_source(src) or obs.obs_group_from_source(src)
          local bw, bh = obs.obs_source_get_width(src), obs.obs_source_get_height(src)
          if inner ~= nil and bw > 0 and bh > 0 then
            scan(inner, r.x, r.y, r.w / bw, r.h / bh, names, found, depth + 1)
          end
        end
      end
    end
  end
  obs.sceneitem_list_release(items)
end

-- Khung cua tung slot ben trong scene `name` (scene mot man). Kem nguoi choi co khung lon nhat.
local function rects_in_scene(name)
  local rects, main = {}, nil
  local src = name and obs.obs_get_source_by_name(name)
  if not src then return rects, nil end
  local names, found = {}, {}
  for slot = 1, N_SLOT do
    if slot_source(slot) ~= "" then names[slot_source(slot)] = true end
  end
  if names[name] then
    local W, H = canvas_size()
    found[name] = rect(0, 0, W, H) -- chinh scene do duoc chon lam o game
  else
    local scene = obs.obs_scene_from_source(src)
    if scene ~= nil then scan(scene, 0, 0, 1, 1, names, found, 0) end
  end
  obs.obs_source_release(src)

  local claimed, best = {}, 0
  for slot = 1, N_SLOT do
    local n = slot_source(slot)
    if found[n] and not claimed[n] then
      claimed[n] = true
      rects[slot] = found[n]
      local area = found[n].w * found[n].h
      if slot <= N_PLAYER and area > best then best, main = area, slot end
    end
  end
  return rects, main
end

---------------------------------------------------------------------------
-- Tao scene / dong bo source
---------------------------------------------------------------------------

-- Them source con thieu, bo source cu do chinh plugin them ma nay khong con dung
local function sync_items(scene)
  with_items(scene, function(items, map)
    for _, it in ipairs(items) do
      local tag = get_tag(it)
      if tag > 0 then
        local still = false
        for _, mapped in pairs(map) do still = still or mapped == it end
        if not still then obs.obs_sceneitem_remove(it) end
      end
    end
    for slot = 1, N_SLOT do
      local name = slot_source(slot)
      if map[slot] then
        set_tag(map[slot], slot)
      elseif name ~= "" and name ~= cfg.scene then
        local src = obs.obs_get_source_by_name(name)
        if src ~= nil then
          local it = obs.obs_scene_add(scene, src)
          if it ~= nil then
            set_tag(it, slot)
            obs.obs_sceneitem_set_scale_filter(it, obs.OBS_SCALE_BICUBIC)
          end
          obs.obs_source_release(src)
        end
      end
    end
  end)
end

-- Doi khung theo vi tri -> theo slot (nguoi choi nao dang o vi tri nao)
local function final_rects()
  local by_pos, out = layout_rects(), {}
  for pos = 1, N_PLAYER do out[order[pos]] = by_pos[pos] end
  for i = N_PLAYER + 1, N_SLOT do out[i] = by_pos[i] end
  return out
end

local function build_scene()
  local src = obs.obs_get_source_by_name(cfg.scene)
  local scene
  if src == nil then
    scene = obs.obs_scene_create(cfg.scene)
    if scene == nil then return false end
    sync_items(scene)
    obs.obs_scene_release(scene)
  else
    scene = obs.obs_scene_from_source(src)
    if scene ~= nil then sync_items(scene) end
    obs.obs_source_release(src)
    if scene == nil then return false end
  end
  requests[#requests + 1] = { kind = "layout" }
  return true
end

---------------------------------------------------------------------------
-- Cat scene
---------------------------------------------------------------------------

local function set_transition(match)
  local list = obs.obs_frontend_get_transitions()
  if list == nil then return end
  for _, t in ipairs(list) do
    if match(t) then
      obs.obs_frontend_set_current_transition(t)
      break
    end
  end
  obs.source_list_release(list)
end

local function finish_settle()
  local s = settle
  settle = nil
  if s.transition then
    set_transition(function(t) return obs.obs_source_get_name(t) == s.transition end)
  end
  if s.reset and program_name() ~= cfg.scene then
    apply(final_rects()) -- de lan sau bam thang vao scene van thay du 4 man
  end
end

-- seamless: hai scene dang hien cung mot game o cung vi tri nen cat thang la lien mach.
-- Neu khong (vi du tu scene TVC) thi dung transition nguoi dung dang chon.
local function cut_to(name, seamless, reset)
  local src = obs.obs_get_source_by_name(name)
  if src == nil then return false end
  local restore = settle and settle.transition or nil
  local wait = SETTLE_TIME
  local now = obs.obs_frontend_get_current_transition()
  if now ~= nil then
    if not seamless then
      if restore then
        set_transition(function(t) return obs.obs_source_get_name(t) == restore end)
        restore = nil
      end
      wait = wait + obs.obs_frontend_get_transition_duration() / 1000
    elseif obs.obs_source_get_unversioned_id(now) ~= "cut_transition" then
      restore = obs.obs_source_get_name(now)
      set_transition(function(t)
        return obs.obs_source_get_unversioned_id(t) == "cut_transition"
      end)
    end
    obs.obs_source_release(now)
  end
  obs.obs_frontend_set_current_scene(src)
  obs.obs_source_release(src)
  settle = { time = wait, transition = restore, reset = reset }
  return true
end

---------------------------------------------------------------------------
-- Hieu ung
---------------------------------------------------------------------------

local function current_rects()
  if anim then return cur end
  local out = {}
  local src = obs.obs_get_source_by_name(cfg.scene)
  if src ~= nil then
    local scene = obs.obs_scene_from_source(src)
    if scene ~= nil then
      with_items(scene, function(_, map)
        for slot, item in pairs(map) do out[slot] = item_rect(item) end
      end)
    end
    obs.obs_source_release(src)
  end
  return out
end

local function start(phase, from, to, lead, goal)
  local tracks = {}
  local pos_of = {}
  for pos, p in ipairs(order) do pos_of[p] = pos end
  cur = {}
  for slot = 1, N_SLOT do
    if from[slot] and to[slot] then
      local step = 0
      if phase ~= "swap" and slot ~= lead then
        step = slot <= N_PLAYER and (pos_of[slot] - 1) or (slot - N_PLAYER)
      end
      tracks[slot] = { from = from[slot], to = to[slot], delay = step * cfg.stagger }
      cur[slot] = from[slot]
    end
  end
  anim = { phase = phase, time = 0, tracks = tracks, goal = goal }
end

local function make_main(player)
  for pos = 1, N_PLAYER do
    if order[pos] == player then
      order[pos], order[1] = order[1], player
      return
    end
  end
end

-- Dang o scene khac: xep san roi cat sang scene 4 man
local function enter(from_scene, player)
  local src = obs.obs_get_source_by_name(cfg.scene)
  if src == nil then
    warn("Chưa có scene \"" .. cfg.scene .. "\". Hãy bấm nút Tạo / cập nhật scene 4 màn.")
    return
  end
  local scene = obs.obs_scene_from_source(src)
  if scene ~= nil then sync_items(scene) end
  obs.obs_source_release(src)
  if scene == nil then return end

  local from, seen = rects_in_scene(from_scene)
  make_main(player or seen or order[1])
  local to = final_rects()
  for slot = 1, N_SLOT do
    from[slot] = from[slot] or away_rect(to[slot], slot > N_PLAYER)
  end
  anim, expanded = nil, false
  restack_all(order[1], false)
  apply(from)
  if cut_to(cfg.scene, seen ~= nil, false) then
    prev_scene, entry_main = from_scene, order[1]
    start("enter", from, to, order[1])
  end
end

-- Dang o scene 4 man: ve lai bo cuc 4 man tu bat ky trang thai nao
local function collapse(player)
  local from = current_rects()
  local swapping = not expanded and not (anim and anim.phase == "exit")
  if player then make_main(player) end
  expanded = false
  restack_all(order[1], false)
  start(swapping and "swap" or "enter", from, final_rects(), order[1])
end

local function scene_names()
  local names = {}
  local list = obs.obs_frontend_get_scenes()
  if list ~= nil then
    for _, s in ipairs(list) do names[#names + 1] = obs.obs_source_get_name(s) end
    obs.source_list_release(list)
  end
  return names
end

local function scene_exists(name)
  if not name or name == "" or name == cfg.scene then return false end
  local src = obs.obs_get_source_by_name(name)
  if src == nil then return false end
  local ok = obs.obs_scene_from_source(src) ~= nil
  obs.obs_source_release(src)
  return ok
end

-- Scene hien nguoi choi nay to nhat (scene rieng cua nguoi choi do)
local function scene_of(player)
  local best, best_area = nil, 0
  for _, name in ipairs(scene_names()) do
    if name ~= cfg.scene then
      local rects, main = rects_in_scene(name)
      local area = main == player and rects[main].w * rects[main].h or 0
      if area > best_area then best, best_area = name, area end
    end
  end
  return best
end

local function exit()
  local goal = nil
  if scene_exists(cfg.return_scene) then
    goal = cfg.return_scene
  else
    if cfg.return_scene == "" and order[1] ~= entry_main then goal = scene_of(order[1]) end
    if not goal and scene_exists(prev_scene) then goal = prev_scene end
  end
  local from = current_rects()
  local to, lead = rects_in_scene(goal)
  local seamless = lead ~= nil
  if not lead then
    local W, H = canvas_size()
    lead = order[1]
    to[lead] = rect(0, 0, W, H)
  end
  local home = final_rects()
  for slot = 1, N_SLOT do
    to[slot] = to[slot] or away_rect(home[slot], slot > N_PLAYER)
  end
  restack_all(lead, true)
  start("exit", from, to, lead, goal)
  anim.seamless = seamless
end

local function handle(req)
  if req.kind == "layout" then
    if not anim and not expanded then
      restack_all(order[1], false)
      apply(final_rects())
    end
    return
  end
  local now = program_name()
  if now == nil then return end
  local here = now == cfg.scene
  local open = here and not expanded and not (anim and anim.phase == "exit")
  if req.kind == "toggle" then
    if open then exit() elseif here then collapse() else enter(now) end
  elseif req.kind == "main" then
    if slot_source(req.player) == "" then return end
    if not here then
      enter(now, req.player)
    elseif not open or order[1] ~= req.player then
      collapse(req.player)
    end
  end
end

local function step_animation(dt)
  anim.time = anim.time + dt
  local ease = easing[cfg.easing] or easing.smooth
  local done = true
  for slot, tr in pairs(anim.tracks) do
    local t = (anim.time - tr.delay) / cfg.duration
    if t < 1 then done = false end
    t = math.max(0, math.min(1, t))
    cur[slot] = t >= 1 and tr.to or mix(tr.from, tr.to, ease(t))
  end
  apply(cur)
  if not done then return end

  local finished = anim
  anim = nil
  if finished.phase == "exit" then
    if program_name() ~= cfg.scene then
      apply(final_rects()) -- nguoi dung da tu chuyen scene giua chung
    elseif finished.goal and cut_to(finished.goal, finished.seamless, true) then
      expanded = false
    else
      expanded = true
    end
  end
end

function script_tick(seconds)
  if not cfg then return end
  if settle then
    settle.time = settle.time - seconds
    if settle.time <= 0 then finish_settle() end
  end
  local started = false
  while #requests > 0 do
    handle(table.remove(requests, 1))
    started = true
  end
  -- khung hinh dau tien giu nguyen vi tri xuat phat; dt bi chan de khong nhay coc khi may khung
  if anim and not started then step_animation(math.min(seconds, 0.05)) end
end

---------------------------------------------------------------------------
-- Giao dien cai dat
---------------------------------------------------------------------------

function script_description()
  return [[<h2>AOE Multiview</h2>
<p>Bấm phím tắt: từ 1 màn game thu nhỏ thành <b>1 màn chính + 3 màn phụ + 4 camera</b>, bấm lần nữa để phóng to trở lại.</p>
<p>Gán phím tắt tại <b>Settings &gt; Hotkeys</b>, tìm chữ <b>AOE</b>.</p>]]
end

function script_defaults(s)
  obs.obs_data_set_default_string(s, "scene", "AOE 4 MÀN")
  obs.obs_data_set_default_string(s, "layout", "right")
  obs.obs_data_set_default_int(s, "margin", 12)
  obs.obs_data_set_default_int(s, "gap", 12)
  obs.obs_data_set_default_int(s, "duration", 800)
  obs.obs_data_set_default_int(s, "stagger", 60)
  obs.obs_data_set_default_string(s, "easing", "smooth")
  obs.obs_data_set_default_string(s, "entry", "slide")
  obs.obs_data_set_default_string(s, "game_fit", "fit")
  obs.obs_data_set_default_string(s, "cam_fit", "fill")
end

local function parse_custom(text)
  local out = {}
  for i, a, b, c, d in text:gmatch("(%d):([%d%.%-]+),([%d%.%-]+),([%d%.%-]+),([%d%.%-]+)") do
    out[tonumber(i)] = { tonumber(a), tonumber(b), tonumber(c), tonumber(d) }
  end
  return out
end

function script_update(s)
  script_settings = s
  local str, int = obs.obs_data_get_string, obs.obs_data_get_int
  local c = {
    scene = str(s, "scene"),
    return_scene = str(s, "return_scene"),
    layout = str(s, "layout"),
    margin = int(s, "margin"),
    gap = int(s, "gap"),
    duration = math.max(0.05, int(s, "duration") / 1000),
    stagger = int(s, "stagger") / 1000,
    easing = str(s, "easing"),
    entry = str(s, "entry"),
    game_fit = str(s, "game_fit"),
    cam_fit = str(s, "cam_fit"),
    custom = parse_custom(str(s, "custom_layout")),
    game = {},
    cam = {},
  }
  if c.scene == "" then c.scene = "AOE 4 MÀN" end
  for i = 1, N_PLAYER do
    c.game[i] = str(s, "game" .. i)
    c.cam[i] = str(s, "cam" .. i)
  end
  cfg = c
end

local function save_custom_layout()
  local src = obs.obs_get_source_by_name(cfg.scene)
  if src == nil then return "Chưa có scene \"" .. cfg.scene .. "\"." end
  local parts, W, H = {}, canvas_size()
  local scene = obs.obs_scene_from_source(src)
  if scene ~= nil and not anim and not expanded then
    with_items(scene, function(_, map)
      for pos = 1, N_SLOT do
        local item = map[pos <= N_PLAYER and order[pos] or pos]
        if item then
          local r = item_rect(item)
          parts[#parts + 1] = string.format("%d:%.6f,%.6f,%.6f,%.6f", pos, r.x / W, r.y / H, r.w / W, r.h / H)
        end
      end
    end)
  end
  obs.obs_source_release(src)
  if #parts == 0 then return "Chưa lưu được: scene 4 màn đang chạy hiệu ứng hoặc chưa có ô nào." end
  obs.obs_data_set_string(script_settings, "custom_layout", table.concat(parts, ";"))
  obs.obs_data_set_string(script_settings, "layout", "custom")
  script_update(script_settings)
  return "Đã lưu bố cục riêng (" .. #parts .. " ô)."
end

local function check_report()
  local lines, seen = {}, {}
  for slot = 1, N_SLOT do
    local label = slot <= N_PLAYER and ("Game " .. slot) or ("Cam " .. (slot - N_PLAYER))
    local name = slot_source(slot)
    if name == "" then
      lines[#lines + 1] = label .. ": chưa chọn"
    else
      local src = obs.obs_get_source_by_name(name)
      if src == nil then
        lines[#lines + 1] = label .. ": không tìm thấy \"" .. name .. "\""
      else
        if seen[name] then lines[#lines + 1] = label .. ": trùng nguồn với " .. seen[name] end
        seen[name] = seen[name] or label
        if obs.obs_source_get_unversioned_id(src) == "ffmpeg_source" then
          local st = obs.obs_source_get_settings(src)
          if obs.obs_data_get_bool(st, "close_when_inactive") then
            lines[#lines + 1] = label .. ": hãy tắt \"Close file when inactive\" trong \"" .. name
              .. "\", nếu không hình sẽ đen vài giây khi chuyển cảnh"
          end
          obs.obs_data_release(st)
        end
        obs.obs_source_release(src)
      end
    end
  end
  if #lines == 0 then return "Đủ 4 game và 4 camera." end
  return table.concat(lines, "\n")
end

local function show(props, text)
  local p = obs.obs_properties_get(props, "status")
  obs.obs_property_set_description(p, text)
  return true
end

function on_build(props)
  if not build_scene() then
    return show(props, "Không tạo được scene. Tên \"" .. cfg.scene .. "\" đang được một nguồn khác dùng.")
  end
  return show(props, "Đã tạo / cập nhật scene \"" .. cfg.scene .. "\".\n" .. check_report())
end

function on_save_layout(props) return show(props, save_custom_layout()) end

function on_toggle_button()
  requests[#requests + 1] = { kind = "toggle" }
  return false
end

local function add_list(props, key, label, options)
  local p = obs.obs_properties_add_list(props, key, label,
    obs.OBS_COMBO_TYPE_LIST, obs.OBS_COMBO_FORMAT_STRING)
  for _, o in ipairs(options) do obs.obs_property_list_add_string(p, o[1], o[2]) end
  return p
end

function script_properties()
  local props = obs.obs_properties_create()

  local options = { { "(không dùng)", "" } }
  local scenes = scene_names()
  local inputs = {}
  local list = obs.obs_enum_sources()
  if list ~= nil then
    for _, s in ipairs(list) do
      if bit.band(obs.obs_source_get_output_flags(s), obs.OBS_SOURCE_VIDEO) ~= 0 then
        inputs[#inputs + 1] = obs.obs_source_get_name(s)
      end
    end
    obs.source_list_release(list)
  end
  table.sort(inputs)
  for _, n in ipairs(inputs) do options[#options + 1] = { n, n } end
  for _, n in ipairs(scenes) do
    if not cfg or n ~= cfg.scene then options[#options + 1] = { "[Scene] " .. n, n } end
  end

  for i = 1, N_PLAYER do add_list(props, "game" .. i, "Game " .. i, options) end
  for i = 1, N_PLAYER do add_list(props, "cam" .. i, "Camera " .. i, options) end

  obs.obs_properties_add_text(props, "scene", "Tên scene 4 màn", obs.OBS_TEXT_DEFAULT)
  obs.obs_properties_add_button(props, "build", "Tạo / cập nhật scene 4 màn", on_build)
  obs.obs_properties_add_button(props, "toggle", "Chạy thử (giống bấm phím tắt)", on_toggle_button)

  local back = {
    { "Tự động: scene của game đang ở màn chính", "" },
    { "Luôn về scene vừa xem trước đó", "@prev" },
  }
  for _, n in ipairs(scenes) do
    if not cfg or n ~= cfg.scene then back[#back + 1] = { n, n } end
  end
  add_list(props, "return_scene", "Khi thu về thì quay lại", back)

  add_list(props, "layout", "Bố cục", {
    { "Màn chính bên trái, 3 màn phụ bên phải", "right" },
    { "Màn chính bên phải, 3 màn phụ bên trái", "left" },
    { "Bố cục riêng đã lưu", "custom" },
  })
  obs.obs_properties_add_button(props, "save_layout", "Lưu vị trí các ô hiện tại làm bố cục riêng", on_save_layout)
  obs.obs_properties_add_int_slider(props, "margin", "Lề ngoài (px)", 0, 80, 1)
  obs.obs_properties_add_int_slider(props, "gap", "Khoảng cách giữa các ô (px)", 0, 60, 1)

  add_list(props, "entry", "Kiểu xuất hiện", {
    { "Trượt từ cạnh màn hình", "slide" },
    { "Phóng to từ giữa ô", "zoom" },
    { "Vừa trượt vừa phóng", "both" },
  })
  add_list(props, "easing", "Chuyển động", {
    { "Mượt (chậm - nhanh - chậm)", "smooth" },
    { "Nhanh rồi hãm dần", "out" },
    { "Nảy nhẹ ở cuối", "back" },
    { "Đều", "linear" },
  })
  obs.obs_properties_add_int_slider(props, "duration", "Thời gian (ms)", 200, 3000, 50)
  obs.obs_properties_add_int_slider(props, "stagger", "Độ trễ giữa các ô (ms)", 0, 300, 10)

  local fits = {
    { "Vừa khung, giữ tỉ lệ", "fit" },
    { "Lấp đầy, cắt phần thừa", "fill" },
    { "Kéo giãn đầy khung", "stretch" },
  }
  add_list(props, "game_fit", "Hình game trong ô", fits)
  add_list(props, "cam_fit", "Camera trong ô", fits)

  obs.obs_properties_add_text(props, "status", cfg and check_report() or "", obs.OBS_TEXT_INFO)
  return props
end

---------------------------------------------------------------------------
-- Phim tat
---------------------------------------------------------------------------

local function add_hotkey(s, key, label, request)
  local id = obs.obs_hotkey_register_frontend(key, label, function(pressed)
    if pressed then requests[#requests + 1] = request end
  end)
  local saved = obs.obs_data_get_array(s, key)
  obs.obs_hotkey_load(id, saved)
  obs.obs_data_array_release(saved)
  hotkeys[key] = id
end

function script_load(s)
  add_hotkey(s, "aoe_mv_toggle", "AOE: Bật / tắt 4 màn", { kind = "toggle" })
  for i = 1, N_PLAYER do
    add_hotkey(s, "aoe_mv_main" .. i, "AOE: Đưa Game " .. i .. " lên màn chính", { kind = "main", player = i })
  end
  log("AOE Multiview sẵn sàng.")
end

function script_save(s)
  for key, id in pairs(hotkeys) do
    local saved = obs.obs_hotkey_save(id)
    obs.obs_data_set_array(s, key, saved)
    obs.obs_data_array_release(saved)
  end
end
