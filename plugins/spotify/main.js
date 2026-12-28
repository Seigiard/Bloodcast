ObjC.import('Foundation')
ObjC.import('AppKit')

const bundle = 'com.spotify.client'

function readJSON(data) {
  const text = $.NSString.alloc.initWithDataEncoding(data, $.NSUTF8StringEncoding)
  return JSON.parse(ObjC.unwrap(text))
}

function settings() {
  const files = $.NSFileManager.defaultManager
  const fields = readJSON(files.contentsAtPath('plugin.json')).preferences
  const directory = ObjC.unwrap($.NSProcessInfo.processInfo.environment.objectForKey('BLOODCAST_PLUGIN_DATA'))
  if (!directory) throw new Error('Missing plugin data directory')
  const path = directory + '/settings.json'
  const saved = files.fileExistsAtPath(path) ? readJSON(files.contentsAtPath(path)) : {}
  if (!saved || typeof saved !== 'object' || Array.isArray(saved)) return null

  const config = {}
  for (const field of fields) {
    const value = field.id in saved ? saved[field.id] : field.default
    if (field.type === 'boolean' && typeof value !== 'boolean') return null
    if (field.type === 'number' && (!Number.isInteger(value) || value < field.min || value > field.max)) return null
    if (field.type === 'select' && !field.options.includes(value)) return null
    config[field.id] = value
  }
  return config
}

function label(value) {
  // Bloodcast limits labels to 256 UTF-16 units. Avoid splitting a surrogate pair.
  return value.slice(0, 256).replace(/[\uD800-\uDBFF]$/, '')
}

function clean(value) {
  return String(value || '').replace(/[\x00-\x1f\x7f-\x9f\u2028\u2029]/g, ' ').trim()
}

function currentTrack(app, decorate, config) {
  const state = app.playerState()
  const track = state === 'stopped' ? null : app.currentTrack()
  const title = track && clean(track.name())
  if (!title) return decorate ? {kind: 'status', items: []} : {kind: 'done', message: 'Spotify stopped'}
  const artist = config.trackFormat === 'Title only' ? '' : clean(track.artist())
  const name = artist ? title + ' · ' + artist : title
  const badge = state === 'paused' ? 'Paused' : 'Playing'
  if (!decorate) return {kind: 'done', message: label(badge + ' · ' + name)}
  return {kind: 'status', items: [
    {kind: 'text', text: label('♫ ' + name), priority: 50},
    {kind: 'badge', text: badge, priority: 20}
  ]}
}

function control(entry, config, mac, application) {
  const running = () => mac.NSRunningApplication.runningApplicationsWithBundleIdentifier(bundle)
  let apps = running()
  const launching = Number(apps.count) === 0
  if (launching) {
    if (entry === 'track') return {kind: 'status', items: []}
    if (!config.autoLaunch) return {kind: 'error', message: 'Spotify is closed'}
    const workspace = mac.NSWorkspace.sharedWorkspace
    const url = workspace.URLForApplicationWithBundleIdentifier(bundle)
    const unavailable = {kind: 'error', message: 'Cannot open Spotify'}
    if (!url || !workspace.openURL(url)) return unavailable
    for (let attempt = 0; attempt < 60; attempt++) {
      delay(0.1)
      apps = running()
      if (Number(apps.count) && apps.firstObject.finishedLaunching) break
    }
    if (!Number(apps.count) || !apps.firstObject.finishedLaunching) return unavailable
  }

  const app = application(apps.firstObject.processIdentifier)
  if (launching) {
    for (let i = 0; i < 15 && app.playerState() === 'stopped'; i++) delay(0.1)
  }
  switch (entry) {
    case 'toggle':
      // Spotify may already have resumed playback while restoring the queue.
      if (launching) app.play()
      else app.playpause()
      break
    case 'next': app.nextTrack(); break
    case 'previous': app.previousTrack(); break
    case 'louder':
    case 'quieter': {
      const delta = entry === 'louder' ? config.volumeStep : -config.volumeStep
      const volume = Math.max(0, Math.min(100, app.soundVolume() + delta))
      app.soundVolume = volume
      return {kind: 'done', message: 'Spotify volume: ' + volume + '%'}
    }
    case 'now':
    case 'track': return currentTrack(app, entry === 'track', config)
  }
  return {kind: 'done'}
}

function processRequest(mac, application) {
  const request = readJSON($.NSFileHandle.fileHandleWithStandardInput.readDataToEndOfFile)
  if (!request || request.v !== 1 || typeof request.id !== 'string' || !/^[1-9][0-9]{0,18}$/.test(request.id)) {
    throw new Error('Invalid Spotify request')
  }
  const reply = result => JSON.stringify(Object.assign({v: 1, id: request.id}, result))
  const error = message => reply({kind: 'error', message})
  const decorate = request.op === 'decorate' && request.entry === 'track'
  const command = request.op === 'invoke' && ['toggle', 'next', 'previous', 'louder', 'quieter', 'now'].includes(request.entry)
  if ((!decorate && !command) || Object.keys(request).length !== 4) return error('Invalid Spotify request')

  let config
  try { config = settings() } catch (_) { return error('Check Spotify settings.json') }
  if (!config) return error('Check Spotify settings.json')
  try {
    return reply(control(request.entry, config, mac, application))
  } catch (_) {
    return error('Cannot access Spotify. Check Automation permissions.')
  }
}

function scriptCommand(entry, mac, application) {
  if (!['toggle', 'next', 'previous', 'louder', 'quieter', 'now'].includes(entry)) {
    throw new Error('Unknown Spotify command')
  }
  const config = settings()
  if (!config) throw new Error('Check Spotify settings.json')
  const result = control(entry, config, mac, application)
  if (result.kind === 'error') throw new Error(result.message)
  return result.message || ''
}

function run(args) {
  if (args.length === 0) return processRequest($, Application)
  return scriptCommand(args[0], $, Application)
}
