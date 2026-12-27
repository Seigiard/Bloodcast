require 'json'
require 'open3'
require 'tempfile'

module Currency
  module_function

  MANIFEST = JSON.parse(File.read(File.join(__dir__, 'plugin.json'))).freeze
  CODES = MANIFEST.fetch('currencies').freeze
  DEFAULTS = MANIFEST.fetch('preferences').to_h { |field| [field.fetch('id'), field.fetch('default')] }.freeze

  def settings(dir)
    path = File.join(dir, 'settings.json')
    return DEFAULTS unless File.exist?(path)

    input = JSON.parse(File.read(path))
    return unless input.is_a?(Hash)
    config = DEFAULTS.merge(input)
    favorites = config['favorites']
    return unless favorites.is_a?(Array) && (favorites - CODES).empty?
    return unless config['precision'].is_a?(Integer) && (0..8).cover?(config['precision'])
    return unless config['refreshHours'].is_a?(Integer) && (1..168).cover?(config['refreshHours'])

    config
  rescue JSON::ParserError, SystemCallError
    nil
  end

  def download
    # Always fetch the same table. Neither the amount nor the currency pair leaves this Mac.
    data, status = Open3.capture2('/usr/bin/curl', '-q', '-fsS', '--max-time', '1.5', '--max-filesize', '65536',
                                 'https://open.er-api.com/v6/latest/USD')
    data if status.success?
  end

  def parse_table(data, now)
    return unless data
    table = JSON.parse(data)
    return unless table.is_a?(Hash) && table['result'] == 'success' && table['base_code'] == 'USD'
    updated = table['time_last_update_unix']
    return unless updated.is_a?(Integer) && updated.between?(1, now)
    rates = table['rates']
    return unless rates.is_a?(Hash) && rates['USD'] == 1
    return unless rates.values.all? { |r| r.is_a?(Numeric) && r.between?(1e-12, 1e12) }

    [updated, rates]
  rescue JSON::ParserError
    nil
  end

  def table(dir, now, hours)
    file = File.join(dir, 'usd.json')
    retry_at = File.join(dir, 'retry')
    old = parse_table(File.read(file), now) if File.file?(file)
    if old && File.mtime(file).to_i + hours * 3600 > now
      return old
    end
    fallback = old && [*old, true]
    return fallback if File.file?(retry_at) && File.read(retry_at).to_i > now

    raw = yield
    fresh = parse_table(raw, now)
    unless fresh
      File.write(retry_at, (now + 60).to_s)
      return fallback
    end
    Tempfile.create('rates', dir) do |tmp|
      tmp.write(raw)
      tmp.close
      File.utime(now, now, tmp.path)
      File.rename(tmp.path, file)
    end
    fresh
  rescue SystemCallError, IOError
    fallback
  end

  def formatted(amount, precision)
    scale = 10**precision
    rounded = (amount * scale).round
    return rounded.to_s if precision.zero?

    whole, fraction = rounded.abs.divmod(scale)
    "#{rounded.negative? ? '-' : ''}#{whole}.#{fraction.to_s.rjust(precision, '0')}"
  end

  def valid?(tokens)
    return false unless tokens.is_a?(Array) && tokens.length.between?(2, 4)
    return false unless tokens.all? { |t| t.is_a?(String) && t.size.between?(1, 64) }
    value, source, join, target = tokens
    value.match?(/\A[+-]?\d+(?:\.\d+)?\z/) && CODES.include?(source) &&
      (!join || %w[in to].include?(join)) && (!target || target.match?(/\A[A-Z]{1,3}\z/))
  end

  def reply(request, dir, now = Time.now.to_i, &fetch)
    response = { v: 1, id: request['id'] }
    tokens = request['tokens']
    unless request.values_at('v', 'op', 'entry') == [1, 'query', 'convert'] && valid?(tokens)
      return response.merge(kind: 'error', message: 'Invalid currency query')
    end

    config = settings(dir)
    return response.merge(kind: 'error', message: 'Check currency settings.json') unless config
    value, source, join, target = tokens
    codes = join ? CODES.select { |code| code.start_with?(target.to_s) } : config['favorites'].uniq
    codes -= [source] unless target == source
    return response.merge(kind: 'results', items: []) if codes.empty?

    updated, rates, stale = table(dir, now, config['refreshHours'], &(fetch || method(:download)))
    return response.merge(kind: 'error', message: 'Exchange rates unavailable') unless rates && rates[source]

    date = Time.at(updated).utc.strftime('%Y-%m-%d')
    stale ||= updated + 86_400 <= now
    note = "#{stale ? 'Cached ' : ''}#{date} · exchangerate-api.com"
    base = Rational(value) / Rational(rates[source].to_s)
    rows = (codes & rates.keys).map do |code|
      number = formatted(base * Rational(rates[code].to_s), config['precision'])
      { id: code.downcase, title: "#{number} #{code}", copy: number, note: note }
    end
    response.merge(kind: 'results', items: rows)
  end
end

if $PROGRAM_NAME == __FILE__
  request = JSON.parse(STDIN.read)
  puts JSON.generate(Currency.reply(request, ENV.fetch('BLOODCAST_PLUGIN_DATA')))
end
