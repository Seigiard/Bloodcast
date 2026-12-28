require 'json'

request = JSON.parse(STDIN.read)
area = request.fetch('window')
puts JSON.generate(v: 1, id: request.fetch('id'), kind: 'frame', anchor: 0,
                   x: 0, y: 0, width: area.fetch('width') / 2, height: area.fetch('height'))
