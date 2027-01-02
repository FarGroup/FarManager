local FAR3 = far.Flavor == "far3"

local function traceback(err)
  return debug.traceback(tostring(err), 2)
end

local function is_in_getplugins(hPlug)
  hPlug = hPlug:rawhandle()
  for _, h in ipairs(far.GetPlugins()) do
    if h:rawhandle() == hPlug then return true end
  end
  return false
end

local function test_deferred_unload_panel(sysId)
  local msysId = FAR3 and win.Uuid(sysId) or sysId
  local hPlug = assert(far.FindPlugin("PFM_GUID", sysId), "panel: FindPlugin failed before test")
  local info = assert(far.GetPluginInformation(hPlug), "panel: GetPluginInformation failed")
  local modName = info.ModuleName

  local ok, err = xpcall(function()
    -- 1. Open plugin panel and move it to the passive side
    assert(Plugin.Menu(msysId), "panel: Plugin.Menu failed to open panel")
    assert(APanel.Plugin, "panel: active panel is not a plugin panel after Plugin.Menu")
    Keys("Tab")
    assert(PPanel.Plugin, "panel: passive panel is not a plugin panel after Tab")

    -- 2. Unload while passive panel is open
    assert(far.UnloadPlugin(hPlug), "panel: UnloadPlugin failed while passive panel is open")
    assert(far.FindPlugin("PFM_GUID", sysId) == nil,
      "panel: FindPlugin(PFM_GUID) should return nil while unload is pending")
    assert(far.FindPlugin("PFM_MODULENAME", modName) == nil,
      "panel: FindPlugin(PFM_MODULENAME) should return nil while unload is pending")
    assert(is_in_getplugins(hPlug), "panel: plugin missing from GetPlugins while passive panel is open")
    local hReload = assert(far.LoadPlugin("PLT_PATH", modName),
      "panel: LoadPlugin should return existing handle while panel is open")
    assert(hReload:rawhandle() == hPlug:rawhandle(),
      "panel: LoadPlugin returned unexpected handle while unload is pending")

    -- 3. Switch back and verify panel still operates
    Keys("Tab")
    assert(APanel.Plugin, "panel: active panel is not a plugin panel after switching back")
    assert(panel.GetPanelInfo(nil, 1), "panel: GetPanelInfo failed on pending-unload panel")

    -- 4. Close panel -> triggers finalization
    panel.ClosePanel(1)
    assert(not APanel.Plugin, "panel: active panel is still a plugin panel after ClosePanel")
    Keys("MsWheelUp")
    assert(not is_in_getplugins(hPlug), "panel: plugin still in GetPlugins after ClosePanel")
  end, traceback)

  -- Close leftover panel on failure so cleanup can finalize and reload the plugin without masking `err`
  if not ok then
    if APanel.Plugin then
      panel.ClosePanel(1)
    elseif PPanel.Plugin then
      panel.ClosePanel(0)
    end
    Keys("MsWheelUp")
  end

  local reloadOk, reloadErr = true, nil
  if not far.FindPlugin("PFM_GUID", sysId) then
    if not far.LoadPlugin("PLT_PATH", modName) then
      reloadOk, reloadErr = false, "panel: failed to reload plugin during cleanup"
    end
  end

  if not ok then
    if not reloadOk then
      err = err .. "\n(cleanup also failed: " .. reloadErr .. ")"
    end
    error(err, 0)
  end
  assert(reloadOk, reloadErr)
end

local function test_deferred_unload_in_dialog(sysId)
  local msysId = FAR3 and win.Uuid(sysId) or sysId
  local hPlug = assert(far.FindPlugin("PFM_GUID", sysId), "dialog: FindPlugin failed before test")
  local modName = assert(far.GetPluginInformation(hPlug), "dialog: GetPluginInformation failed").ModuleName

  local ok, err = xpcall(function()
    assert(Plugin.Config(msysId), "dialog: Plugin.Config failed to open config dialog")
    assert(Area.Dialog, "dialog: expected Dialog area after Plugin.Config")
    assert(far.UnloadPlugin(hPlug), "dialog: UnloadPlugin failed inside config dialog")
    assert(far.FindPlugin("PFM_GUID", sysId) == nil,
      "dialog: FindPlugin(PFM_GUID) should return nil while unload is pending")
    assert(far.FindPlugin("PFM_MODULENAME", modName) == nil,
      "dialog: FindPlugin(PFM_MODULENAME) should return nil while unload is pending")
    assert(is_in_getplugins(hPlug), "dialog: plugin missing from GetPlugins while config dialog is open")

    Keys("Esc")
    assert(not Area.Dialog, "dialog: config dialog did not close after Esc")

    -- Yield one main-loop tick so Manager::ProcessMainLoop() runs CheckUnloadedPlugins()
    Keys("MsWheelUp")
    assert(not is_in_getplugins(hPlug), "dialog: plugin still in GetPlugins after closing config dialog")
  end, traceback)

  -- Close dialog on failure so cleanup can finalize and reload the plugin without masking `err`
  if Area.Dialog then
    Keys("Esc")
    Keys("MsWheelUp")
  end

  local reloadOk, reloadErr = true, nil
  if not far.FindPlugin("PFM_GUID", sysId) then
    if not far.LoadPlugin("PLT_PATH", modName) then
      reloadOk, reloadErr = false, "dialog: failed to reload plugin during cleanup"
    end
  end

  if not ok then
    if not reloadOk then
      err = err .. "\n(cleanup also failed: " .. reloadErr .. ")"
    end
    error(err, 0)
  end
  assert(reloadOk, reloadErr)
end

local TmpPanelId = FAR3 and win.Uuid("B77C964B-E31E-4D4C-8FE5-D6B0C6853E7C") or 0xB77C964B

local function test_all()
  test_deferred_unload_panel(TmpPanelId)
  test_deferred_unload_in_dialog(TmpPanelId)
end

return {
  test_all = test_all;
}
