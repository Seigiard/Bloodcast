require 'minitest/autorun'
require 'tmpdir'
require 'json'
require 'open3'

class SpotifyTest < Minitest::Test
  PLUGIN = File.expand_path('../../plugins/spotify', __dir__)
  COMMAND = JSON.parse(File.read(File.join(PLUGIN, 'plugin.json'))).fetch('run')

  def setup
    @dir = Dir.mktmpdir
  end

  def teardown
    FileUtils.remove_entry(@dir)
  end

  def execute(command, input)
    output, error, result = Open3.capture3({'BLOODCAST_PLUGIN_DATA' => @dir}, *command,
                                           stdin_data: input, chdir: PLUGIN)
    assert result.success?, error
    JSON.parse(output, symbolize_names: true)
  end

  def check_request(entry, expected, op: 'invoke', writes: [], running: true, state: 'playing', volume: 40,
                    restoring: false, denied: false, title: 'Midnight City')
    # #given
    input = JSON.generate(v: 1, id: '729', op: op, entry: entry)
    script = <<~JXA
      function run() {
        const events = []
        const apps = {count: "#{running ? 1 : 0}", firstObject: {processIdentifier: 89, finishedLaunching: true}}
        const fake = {NSWorkspace: {sharedWorkspace: {
          URLForApplicationWithBundleIdentifier: id => id,
          openURL: url => {
            if (url !== 'com.spotify.client') return false
            events.push('open')
            apps.count = '1'
            return true
          }
        }}, NSRunningApplication: {
          runningApplicationsWithBundleIdentifier: id => ({'com.spotify.client': apps})[id]
        }}
        let restoring = #{restoring}
        const player = {
          play: () => events.push('play'),
          playpause: () => {
            events.push('toggle')
            if (#{denied}) throw new Error('Not authorized to send Apple events')
          },
          nextTrack: () => events.push('next'),
          previousTrack: () => events.push('previous'),
          get soundVolume() { return () => #{volume} },
          set soundVolume(value) { events.push(value) },
          playerState: () => {
            if (restoring) { restoring = false; return 'stopped' }
            return #{state.to_json}
          },
          currentTrack: () => ({name: () => #{title.to_json}, artist: () => 'M83'})
        }
        const main = (function() {
          #{File.read(File.join(PLUGIN, COMMAND.last))}
          return processRequest
        })()
        const result = JSON.parse(main(fake, pid => ({89: player})[pid]))
        return JSON.stringify({result, events})
      }
    JXA

    # #when
    observed = execute([*COMMAND[0...-1], '-e', script], input)

    # #then
    assert_equal({result: {v: 1, id: '729'}.merge(expected), events: writes}, observed)
  end

  def test_manifest_starts_jxa_and_rejects_an_invalid_operation
    command = ['/usr/bin/osascript', '-l', 'JavaScript']
    assert_equal command, COMMAND[0...-1]
    input = JSON.generate(v: 1, id: '31', op: 'decorate', entry: 'toggle')
    assert_equal({v: 1, id: '31', kind: 'error', message: 'Invalid Spotify request'}, execute(COMMAND, input))
  end

  def test_toggle_once
    check_request('toggle', {kind: 'done'}, writes: ['toggle'])
  end

  def test_skip_once
    check_request('next', {kind: 'done'}, writes: ['next'])
  end

  def test_previous_once
    check_request('previous', {kind: 'done'}, writes: ['previous'])
  end

  def test_volume_up
    check_request('louder', {kind: 'done', message: 'Spotify volume: 50%'}, writes: [50])
  end

  def test_volume_down
    check_request('quieter', {kind: 'done', message: 'Spotify volume: 30%'}, writes: [30])
  end

  def test_volume_step_from_settings
    File.write(File.join(@dir, 'settings.json'), JSON.generate(volumeStep: 7))
    check_request('louder', {kind: 'done', message: 'Spotify volume: 47%'}, writes: [47])
  end

  def test_disabled_auto_launch_keeps_spotify_closed
    File.write(File.join(@dir, 'settings.json'), JSON.generate(autoLaunch: false))
    check_request('next', {kind: 'error', message: 'Spotify is closed'}, running: false)
  end

  def test_title_only_track_display
    File.write(File.join(@dir, 'settings.json'), JSON.generate(trackFormat: 'Title only'))
    check_request('track', {kind: 'status', items: [
      {kind: 'text', text: '♫ Midnight City', priority: 50},
      {kind: 'badge', text: 'Playing', priority: 20}
    ]}, op: 'decorate')
  end

  def test_invalid_settings_prevent_player_changes
    File.write(File.join(@dir, 'settings.json'), JSON.generate(volumeStep: 0))
    check_request('quieter', {kind: 'error', message: 'Check Spotify settings.json'})
  end

  def test_volume_ceiling
    check_request('louder', {kind: 'done', message: 'Spotify volume: 100%'}, volume: 95, writes: [100])
  end

  def test_volume_floor
    check_request('quieter', {kind: 'done', message: 'Spotify volume: 0%'}, volume: 5, writes: [0])
  end

  def test_now_playing_while_paused
    check_request('now', {kind: 'done', message: 'Paused · Midnight City · M83'}, state: 'paused')
  end

  def test_track_accessories
    check_request('track', {kind: 'status', items: [
      {kind: 'text', text: '♫ Midnight City · M83', priority: 50},
      {kind: 'badge', text: 'Playing', priority: 20}
    ]}, op: 'decorate')
  end

  def test_closed_player_clears_the_row
    check_request('track', {kind: 'status', items: []}, op: 'decorate', running: false)
  end

  def test_stopped_player_clears_the_row
    check_request('track', {kind: 'status', items: []}, op: 'decorate', state: 'stopped')
  end

  def test_closed_player_opens_and_plays_once
    check_request('toggle', {kind: 'done'}, running: false, state: 'paused', writes: %w[open play])
  end

  def test_closed_player_opens_and_skips_once
    check_request('next', {kind: 'done'}, running: false, writes: %w[open next])
  end

  def test_closed_player_opens_and_goes_back_once
    check_request('previous', {kind: 'done'}, running: false, writes: %w[open previous])
  end

  def test_closed_player_opens_and_increases_volume_once
    check_request('louder', {kind: 'done', message: 'Spotify volume: 50%'}, running: false, writes: ['open', 50])
  end

  def test_closed_player_opens_and_decreases_volume_once
    check_request('quieter', {kind: 'done', message: 'Spotify volume: 30%'}, running: false, writes: ['open', 30])
  end

  def test_closed_player_opens_and_reports_track_without_playing
    check_request('now', {kind: 'done', message: 'Paused · Midnight City · M83'},
                  running: false, state: 'paused', restoring: true, writes: ['open'])
  end

  def test_automation_error_is_reported_without_retrying
    check_request('toggle', {kind: 'error', message: 'Cannot access Spotify. Check Automation permissions.'},
                  denied: true, writes: ['toggle'])
  end

  def test_track_text_fits_the_host_utf16_limit
    check_request('track', {kind: 'status', items: [
      {kind: 'text', text: '♫ ' + '🎧' * 127, priority: 50},
      {kind: 'badge', text: 'Playing', priority: 20}
    ]}, op: 'decorate', title: '🎧' * 130)
  end

  def test_decorator_cannot_invoke_a_command
    check_request('toggle', {kind: 'error', message: 'Invalid Spotify request'}, op: 'decorate')
  end
end

class SpotifyScriptsTest < Minitest::Test
  def test_installed_scripts_use_the_shared_controller_without_plugin_host
    Dir.mktmpdir("Spotify user's home") do |home|
      installer = File.expand_path('../../scripts/install-spotify', __dir__)
      env = { 'HOME' => home }
      _, error, result = Open3.capture3(env, installer)
      assert result.success?, error
      dir = File.join(home, '.bloodcast/scripts/spotify')
      controller = File.join(dir, '.controller/main.js')
      File.open(controller, 'a') do |file|
        file.write <<~JXA
          function run(args) {
            const events = []
            const apps = {count: 1, firstObject: {processIdentifier: 89}}
            const mac = {NSRunningApplication: {runningApplicationsWithBundleIdentifier: () => apps}}
            const app = {
              playerState: () => 'playing',
              currentTrack: () => ({name: () => 'Midnight City', artist: () => 'M83'}),
              playpause: () => events.push('toggle'),
              nextTrack: () => events.push('next'),
              previousTrack: () => events.push('previous'),
              get soundVolume() { return () => 40 },
              set soundVolume(value) { events.push(value) }
            }
            const result = scriptCommand(args[0], mac, () => app)
            return JSON.stringify([result, events])
          }
        JXA
      end
      data = File.join(home, '.bloodcast/plugin-data/spotify')
      FileUtils.mkdir_p(data)
      File.write(File.join(data, 'settings.json'), JSON.generate(volumeStep: 7))
      expected = {
        'toggle' => ['', ['toggle']], 'next' => ['', ['next']], 'previous' => ['', ['previous']],
        'louder' => ['Spotify volume: 47%', [47]], 'quieter' => ['Spotify volume: 33%', [33]],
        'now' => ['Playing · Midnight City · M83', []]
      }
      assert_equal expected.keys.sort, Dir.glob("#{dir}/*.sh").map { |file| File.basename(file, '.sh') }.sort
      expected.each do |name, reply|
        file = File.join(dir, "#{name}.sh")
        mode = name == 'now' ? 'inline' : 'silent'
        assert_includes File.readlines(file, chomp: true), "# @raycast.mode #{mode}"
        out, error, result = Open3.capture3(env, '/bin/sh', file)
        assert result.success?, error
        assert_equal reply, JSON.parse(out)
      end
      before = File.read(controller)
      _, _, result = Open3.capture3(env, installer)
      refute result.success?
      assert_equal before, File.read(controller)
    end
  end
end
