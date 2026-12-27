require 'json'
require 'minitest/autorun'
require 'tmpdir'
require_relative '../../plugins/writing/main'

class WritingTest < Minitest::Test
  def run_command(command, text, settings = {})
    Dir.mktmpdir do |dir|
      File.write(File.join(dir, 'settings.json'), JSON.generate(settings.merge('command'=>command)))
      request = {'v'=>1,'op'=>'invoke','id'=>'9','entry'=>'grammar','text'=>text}
      Writing.reply(request, dir)
    end
  end

  def test_selection_and_prompt_go_to_stdin
    text = "Don't run $(echo injected)\nПривіт 👋"
    command = %q{/usr/bin/ruby -rjson -e 'abort unless ARGV == ["two words"]; puts JSON.generate(JSON.parse(STDIN.read).values_at("task","source"))' "two words"}
    result = run_command(command, text, 'grammar'=>'Keep emojis.')
    assert_equal 'text', result[:kind]
    assert_equal ['Keep emojis.', text], JSON.parse(result[:text])
  end

  def test_failure_does_not_expose_partial_output
    result = run_command(%q{/usr/bin/ruby -e 'puts "partial"; exit 1'}, 'input')
    assert_equal 'error', result[:kind]
    refute result.key?(:text)
  end

  def test_empty_output_is_not_a_replacement
    assert_equal 'error', run_command('/usr/bin/true', 'input')[:kind]
  end

  def test_empty_input_is_not_sent
    assert_equal 'error', run_command('/bin/echo ok', " \n")[:kind]
  end
end
