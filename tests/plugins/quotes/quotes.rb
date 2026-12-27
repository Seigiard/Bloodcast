require 'json'

request = JSON.parse(STDIN.read)
raise unless request.values_at('op', 'entry') == %w[query convert]
tokens = request.fetch('tokens')
log = File.join(ENV.fetch('BLOODCAST_PLUGIN_DATA'), 'requests')
File.open(log, 'a') { |f| f.puts tokens.join(' ') }
item = {id: 'quote', title: tokens.join(' '), copy: tokens.first}
case tokens.first
when '42'
  item[:url] = 'https://example.com'
when '43'
  item[:copy] = "invalid\tcolumn"
when '44'
  if File.readlines(log).count("44 UAH in EUR\n") == 1
    item[:note] = 'Superseded'
    sleep 0.6
  end
end
puts JSON.generate(v: 1, id: request.fetch('id'), kind: 'results', items: [item])
