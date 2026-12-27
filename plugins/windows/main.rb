require 'json'

module Windows
  module_function

  MANIFEST = JSON.parse(File.read(File.join(__dir__, 'plugin.json'))).freeze
  DEFAULTS = MANIFEST.fetch('preferences').to_h { |f| [f.fetch('id'), f.fetch('default')] }.freeze

  def settings(dir)
    file = File.join(dir, 'settings.json')
    data = File.exist?(file) ? JSON.parse(File.read(file)) : {}
    return unless data.is_a?(Hash)
    config = DEFAULTS.merge(data)
    return unless [true, false].include?(config['cycle'])
    return unless config['gap'].is_a?(Integer) && config['gap'].between?(0, 100)
    config
  rescue JSON::ParserError, SystemCallError
    nil
  end

  def tile(entry, area, config)
    gap = config.fetch('gap')
    width = area.fetch('width') - 2 * gap
    height = area.fetch('height') - 2 * gap
    frame = {x:gap, y:gap, width:width, height:height, anchor:0}
    return frame if entry == 'maximize'

    vertical = entry == 'center-half' && height > width
    extent = vertical ? height : width
    step = config.fetch('cycle') ? area.fetch('repeat') % 3 : 0
    fraction = [Rational(1,2), Rational(1,3), Rational(2,3)].fetch(step)
    # Complementary tiles share one rounded edge, even on odd-width screens.
    size = ((extent + gap) * fraction).round - gap
    case entry
    when 'left-half'
      frame.merge(width:size)
    when 'right-half'
      edge = ((extent + gap) * (1 - fraction)).round
      frame.merge(x:gap + edge, width:extent - edge, anchor:2)
    when 'center-half'
      size = (extent * fraction).round
      middle = gap + ((extent - size + 1) / 2)
      vertical ? frame.merge(y:middle, height:size, anchor:1) : frame.merge(x:middle, width:size, anchor:1)
    end
  end

  def reply(request, dir)
    response = {v:1, id:request['id']}
    area = request['window']
    entry = request['entry']
    unless request['v'] == 1 && request['op'] == 'invoke' && area.is_a?(Hash) &&
           %w[width height repeat].all? { |key| area[key].is_a?(Integer) && area[key] >= 0 } &&
           MANIFEST['commands'].any? { |c| c['id'] == entry }
      return response.merge(kind:'error', message:'Invalid window request')
    end
    return response.merge(kind:'restore') if entry == 'restore'
    config = settings(dir)
    return response.merge(kind:'error', message:'Check Windows settings.json') unless config
    frame = tile(entry, area, config)
    return response.merge(kind:'error', message:'Reduce the window gap') if frame[:width] <= 0 || frame[:height] <= 0
    response.merge(frame).merge(kind:'frame')
  end
end

if $PROGRAM_NAME == __FILE__
  puts JSON.generate(Windows.reply(JSON.parse(STDIN.read), ENV.fetch('BLOODCAST_PLUGIN_DATA')))
end
