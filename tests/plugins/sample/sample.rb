require 'json'
request = JSON.parse(STDIN.read)
File.open(File.join(ENV.fetch('BLOODCAST_PLUGIN_DATA'), 'events'), 'a') { |f| f.puts request.fetch('entry') }
result = {v: 1, id: request.fetch('id')}
case request.fetch('entry')
when 'info'
  raise unless request.fetch('op') == 'decorate'
  result.merge!(kind: 'status', items: [{kind: 'text', text: 'Ready', priority: 40}])
when 'fire', 'report'
  raise unless request.fetch('op') == 'invoke'
  result.merge!(kind: 'done', message: 'Sent')
when 'bad'
  result.merge!(kind: 'done', id: '999999', message: 'Sent')
end
puts JSON.generate(result)
