require 'minitest/autorun'
require 'tmpdir'
require_relative '../../plugins/windows/main'

class WindowsTest < Minitest::Test
  def request(entry, repeat = 0, width = 1440, height = 850, settings = {})
    Dir.mktmpdir do |dir|
      File.write(File.join(dir, 'settings.json'), JSON.generate(settings))
      Windows.reply({'op'=>'invoke', 'entry'=>entry, 'v'=>1, 'id'=>'7',
                     'window'=>{'width'=>width, 'height'=>height, 'repeat'=>repeat}}, dir)
    end
  end

  def test_cycle
    # #given
    presses = [0, 1, 2, 3]
    # #when
    sizes = presses.map { |i| request('left-half', i).fetch(:width) }
    # #then
    assert_equal [720, 480, 960, 720], sizes
  end

  def test_shared_edge
    # #given
    width = 1441
    # #when
    left = request('left-half', 0, width)
    right = request('right-half', 0, width)
    # #then
    assert_equal [721,721,720,2], [left[:width],right[:x],right[:width],right[:anchor]]
  end

  def test_center
    # #given
    entry = 'center-half'
    # #when
    landscape = request(entry, 2)
    portrait = request(entry, 1, 900, 1440)
    # #then
    assert_equal [240,0,960,850], landscape.values_at(:x,:y,:width,:height)
    assert_equal [0,480,900,480], portrait.values_at(:x,:y,:width,:height)
  end

  def test_settings
    # #given
    settings = {cycle:false, gap:10}
    # #when
    right = request('right-half', 1, 1440, 850, settings)
    full = request('maximize', 0, 1440, 850, settings)
    # #then
    assert_equal [725,10,705,830], right.values_at(:x,:y,:width,:height)
    assert_equal [10,10,1420,830], full.values_at(:x,:y,:width,:height)
  end

  def test_restore
    # #given
    entry = 'restore'
    # #when
    result = request(entry)
    # #then
    assert_equal({v:1,id:'7',kind:'restore'},result)
  end
end
