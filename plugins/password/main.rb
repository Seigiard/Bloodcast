require 'json'
require 'securerandom'

module Password
  module_function

  FIELDS = JSON.parse(File.read(File.join(__dir__, 'plugin.json'))).fetch('preferences')
               .to_h { |field| [field.fetch('id'), field] }.freeze
  DEFAULTS = FIELDS.transform_values { |field| field.fetch('default') }.freeze

  GROUPS = {
    'Uppercase' => ('A'..'Z').to_a.join.delete('OIS'),
    'Lowercase' => ('a'..'z').to_a.join.delete('l'),
    'Digits' => '2346789',
    'Symbols' => '!@.-_*'
  }.freeze

  def generate(length, classes)
    groups = classes.map { |name| GROUPS.fetch(name) }
    alphabet = groups.join
    # Reject the entire draw to keep every valid string equally likely.
    loop do
      value = Array.new(length) { alphabet[SecureRandom.random_number(alphabet.size)] }.join
      return value if groups.all? { |group| value.each_char.any? { |ch| group.include?(ch) } }
    end
  end

  def valid_number?(key, value)
    field = FIELDS.fetch(key)
    value.is_a?(Integer) && value.between?(field.fetch('min'), field.fetch('max'))
  end

  def reply(request, dir)
    response = {v: 1, id: request['id']}
    unless request.values_at('v', 'op', 'entry') == [1, 'invoke', 'generate'] &&
           (request.keys - %w[v id op entry number]).empty?
      return response.merge(kind: 'error', message: 'Invalid generator request')
    end

    file = File.join(dir, 'settings.json')
    config = File.exist?(file) ? JSON.parse(File.read(file)) : {}
    return response.merge(kind: 'error', message: 'Check password settings') unless config.is_a?(Hash)
    config = DEFAULTS.merge(config)
    length = request.fetch('number', config['length'])
    seconds = config['clearSeconds']
    classes = config['classes']
    unless valid_number?('length', length)
      return response.merge(kind: 'error', message: 'Enter a length from 5 to 1024')
    end
    unless valid_number?('clearSeconds', seconds) && classes.is_a?(Array) && !classes.empty? &&
           classes.uniq == classes && (classes - FIELDS['classes']['options']).empty?
      return response.merge(kind: 'error', message: 'Check password settings and select at least one character group')
    end

    response.merge(kind: 'secret', value: generate(length, classes), seconds: seconds)
  rescue JSON::ParserError, SystemCallError
    response.merge(kind: 'error', message: 'Check the generator and password settings')
  end
end

if $PROGRAM_NAME == __FILE__
  request = JSON.parse(STDIN.read)
  puts JSON.generate(Password.reply(request, ENV.fetch('BLOODCAST_PLUGIN_DATA')))
end
