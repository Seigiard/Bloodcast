require 'minitest/autorun'
require 'tmpdir'
require_relative '../../plugins/password/main'

class PasswordTest < Minitest::Test
  def generate(config = {}, override = {})
    Dir.mktmpdir do |dir|
      File.write(File.join(dir, 'settings.json'), JSON.generate(config))
      Password.reply({'v'=>1, 'id'=>'7', 'op'=>'invoke', 'entry'=>'generate'}.merge(override), dir)
    end
  end

  def test_default
    # #given
    required = [/[A-Z]/, /[a-z]/, /[0-9]/, /[^a-zA-Z0-9]/]
    # #when
    result = generate
    # #then
    assert_equal 'secret', result[:kind]
    assert_equal 90, result[:seconds]
    assert_equal 16, result[:value].length
    assert required.all? { |pattern| result[:value].match?(pattern) }
    refute result.key?(:message)
  end

  def test_numeric_override
    # #given
    config = {classes:['Digits'], length:12, clearSeconds:45}
    # #when
    result = generate(config, 'number'=>24)
    # #then
    assert_equal 'secret', result[:kind]
    assert result[:value].match?(/\A[0-9]{24}\z/)
    assert_equal 45, result[:seconds]
  end

  def test_limits
    # #given
    sizes = [4,5,1024,1025]
    # #when
    answers = sizes.map { |n| generate({}, 'number'=>n) }
    # #then
    assert_equal ['error','secret','secret','error'], answers.map { |a| a[:kind] }
    assert_equal [nil,5,1024,nil], answers.map { |a| a[:value]&.size }
  end

  def test_invalid_settings
    # #given
    invalid = [{classes:[]},{classes:['Other']},{clearSeconds:0}]
    # #when
    answers = invalid.map { |config| generate(config) }
    # #then
    assert_equal %w[error error error], answers.map { |a| a[:kind] }
    refute answers.any? { |a| a.key?(:value) }
  end
end
