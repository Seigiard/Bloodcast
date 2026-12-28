require 'minitest/autorun'
require 'tmpdir'
require 'json'
require 'open3'

class SpotifyTest < Minitest::Test
  INSTALLER = File.expand_path('../../scripts/install-spotify', __dir__)
  SOURCE = File.expand_path('../../scripts/spotify.js', __dir__)

  def setup
    @home = Dir.mktmpdir("Spotify user's home")
    @dir = File.join(@home, '.bloodcast/plugin-data/spotify')
    @scripts = File.join(@home, '.bloodcast/scripts/spotify')
    FileUtils.mkdir_p(@dir)
  end

  def teardown
    FileUtils.remove_entry(@home)
  end

  def check_request(entry, expected, refresh: false, writes: [], running: true, state: 'playing', volume: 40,
                    restoring: false, denied: false, title: 'Midnight City')
    # #given
    script = <<~JXA
      #{File.read(SOURCE)}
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
        try {
          const result = scriptCommand(#{entry.to_json}, fake, pid => ({89: player})[pid])
          return JSON.stringify({result, events})
        } catch (e) {
          return JSON.stringify({error: e.message, events})
        }
      }
    JXA

    # #when
    env = {'HOME' => @home, 'BLOODCAST_REFRESH' => refresh ? '1' : nil}
    output, error, result = Open3.capture3(env, '/usr/bin/osascript', '-l', 'JavaScript', '-e', script)

    # #then
    assert result.success?, error
    observed = JSON.parse(output, symbolize_names: true)
    reply = expected.is_a?(Hash) ? expected : {result: expected}
    assert_equal reply.merge(events: writes), observed
  end

  def test_unknown_command_never_launches_the_player
    check_request('unknown', {error: 'Unknown Spotify command'}, running: false)
  end

  def test_toggle_once
    check_request('toggle', '', writes: ['toggle'])
  end

  def test_skip_once
    check_request('next', '', writes: ['next'])
  end

  def test_previous_once
    check_request('previous', '', writes: ['previous'])
  end

  def test_volume_up
    check_request('louder', 'Spotify volume: 50%', writes: [50])
  end

  def test_volume_down
    check_request('quieter', 'Spotify volume: 30%', writes: [30])
  end

  def test_volume_step_from_settings
    File.write(File.join(@dir, 'settings.json'), JSON.generate(volumeStep: 7))
    check_request('louder', 'Spotify volume: 47%', writes: [47])
  end

  def test_disabled_auto_launch_keeps_spotify_closed
    File.write(File.join(@dir, 'settings.json'), JSON.generate(autoLaunch: false))
    check_request('next', {error: 'Spotify is closed'}, running: false)
  end

  def test_title_only_track_display
    File.write(File.join(@dir, 'settings.json'), JSON.generate(trackFormat: 'Title only'))
    check_request('now', 'Playing · Midnight City', refresh: true)
  end

  def test_invalid_settings_prevent_player_changes
    File.write(File.join(@dir, 'settings.json'), JSON.generate(volumeStep: 0))
    check_request('quieter', {error: 'Check Spotify settings.json'})
  end

  def test_volume_ceiling
    check_request('louder', 'Spotify volume: 100%', volume: 95, writes: [100])
  end

  def test_volume_floor
    check_request('quieter', 'Spotify volume: 0%', volume: 5, writes: [0])
  end

  def test_now_playing_while_paused
    check_request('now', 'Paused · Midnight City · M83', state: 'paused')
  end

  def test_refresh_reports_playback_state
    check_request('now', 'Playing · Midnight City · M83', refresh: true)
    check_request('now', 'Paused · Midnight City · M83', refresh: true, state: 'paused')
  end

  def test_closed_player_clears_the_row
    check_request('now', '', refresh: true, running: false)
  end

  def test_stopped_player_clears_the_row
    check_request('now', '', refresh: true, state: 'stopped')
  end

  def test_closed_player_opens_and_plays_once
    check_request('toggle', '', running: false, state: 'paused', writes: %w[open play])
  end

  def test_closed_player_opens_and_skips_once
    check_request('next', '', running: false, writes: %w[open next])
  end

  def test_closed_player_opens_and_goes_back_once
    check_request('previous', '', running: false, writes: %w[open previous])
  end

  def test_closed_player_opens_and_increases_volume_once
    check_request('louder', 'Spotify volume: 50%', running: false, writes: ['open', 50])
  end

  def test_closed_player_opens_and_decreases_volume_once
    check_request('quieter', 'Spotify volume: 30%', running: false, writes: ['open', 30])
  end

  def test_closed_player_opens_and_reports_track_without_playing
    check_request('now', 'Paused · Midnight City · M83',
                  running: false, state: 'paused', restoring: true, writes: ['open'])
  end

  def test_automation_error_is_reported_without_retrying
    check_request('toggle', {error: 'Cannot access Spotify. Check Automation permissions.'},
                  denied: true, writes: ['toggle'])
  end

  def test_track_text_fits_the_host_utf16_limit
    check_request('now', 'Playing · ' + '🎧' * 123, refresh: true, title: '🎧' * 130)
    check_request('now', 'Playing · A' + '🎧' * 122, refresh: true, title: 'A' + '🎧' * 130)
  end

  def test_refresh_cannot_invoke_a_player_command
    %w[toggle next previous louder quieter].each do |command|
      check_request(command, {error: 'Only Now Playing can refresh'}, running: false, refresh: true)
    end
  end

  def test_installed_scripts_run_from_their_approved_bytes
    # #given
    # Install into an isolated home with a fake player. Even a regression cannot control the user's player.
    source = File.join(@home, 'source')
    Dir.mkdir(source)
    installer = File.join(source, 'install-spotify')
    FileUtils.cp(INSTALLER, installer)
    File.write(File.join(source, 'spotify.js'), File.read(SOURCE) + <<~JXA)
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
    File.write(File.join(@dir, 'settings.json'), JSON.generate(volumeStep: 7))
    env = {'HOME' => @home, 'BLOODCAST_REFRESH' => nil}
    _, error, result = Open3.capture3(env, [installer, installer])
    assert result.success?, error
    FileUtils.remove_entry(source)
    expected = {
      'toggle' => ['', ['toggle']], 'next' => ['', ['next']], 'previous' => ['', ['previous']],
      'louder' => ['Spotify volume: 47%', [47]], 'quieter' => ['Spotify volume: 33%', [33]],
      'now' => ['Playing · Midnight City · M83', []]
    }
    assert_equal expected.keys.map { |id| "#{id}.sh" }.sort, Dir.children(@scripts).sort
    expected.each do |name, reply|
      file = File.join(@scripts, "#{name}.sh")
      headers = File.readlines(file, chomp: true)
      mode = name == 'now' ? 'inline' : 'silent'
      assert_includes headers, "# @raycast.mode #{mode}"
      assert_equal name == 'now', headers.include?('# @raycast.refreshTime 5s')
      assert_equal name == 'now', headers.include?('# @bloodcast.target com.spotify.client')
      out, error, result = Open3.capture3(env, [file, file])
      assert result.success?, error
      assert_equal reply, JSON.parse(out)
    end
    file = File.join(@scripts, 'now.sh')
    bytes = File.read(file)
    out, error, result = Open3.capture3(env.merge('BLOODCAST_REFRESH' => '1'), '/bin/sh', '-c', bytes, file, chdir: @scripts)
    assert result.success?, error
    assert_equal expected.fetch('now'), JSON.parse(out)
    _, _, result = Open3.capture3(env, [INSTALLER, INSTALLER])
    refute result.success?
    assert_equal bytes, File.read(file)
  end
end
