require 'minitest/autorun'
require 'tmpdir'
require_relative '../../plugins/currency/main'

class CurrencyTest < Minitest::Test
  def setup
    @dir = Dir.mktmpdir
    @now = Time.utc(2026, 12, 26, 12).to_i
    @data = JSON.generate(result: 'success', base_code: 'USD', time_last_update_unix: @now,
                          rates: { USD: 1, EUR: 0.8, UAH: 40, EGP: 50, PLN: 4, CZK: 20 })
  end

  def teardown
    FileUtils.remove_entry(@dir)
  end

  def query(text, now: @now, &fetch)
    request = { 'id' => '42', 'v' => 1, 'op' => 'query', 'entry' => 'convert', 'tokens' => text.split }
    Currency.reply(request, @dir, now, &(fetch || -> { @data }))
  end

  def test_cross_rate_and_numeric_copy
    # #given
    expected = { v: 1, id: '42', kind: 'results', items: [
      { id: 'eur', title: '4.00 EUR', copy: '4.00', note: '2026-12-26 · exchangerate-api.com' }
    ] }
    # #when
    result = query('200 UAH in EUR')
    # #then
    assert_equal expected, result
  end

  def test_favorites_in_user_order_without_source
    # #given
    File.write(File.join(@dir, 'settings.json'), JSON.generate(favorites: %w[UAH PLN USD], precision: 3))
    # #when
    result = query('-2.50 UAH')
    # #then
    assert_equal ['-0.250 PLN', '-0.063 USD'], result.fetch(:items).map { |r| r[:title] }
  end

  def test_browse_and_filter_currencies
    # #given
    requests = ['1 USD in', '1 USD in E', '1 USD to EU', '1 EUR in EUR', '1 USD in XYZ']
    # #when
    results = requests.map { |text| query(text).fetch(:items).map { |r| r[:id] } }
    # #then
    assert_equal [%w[czk egp eur pln uah], %w[egp eur], ['eur'], ['eur'], []], results
  end

  def test_cached_day_requires_no_network
    # #given
    query('1 EUR in USD')
    # #when
    reply = query('1 USD in UAH', now: @now + 3600) { flunk 'unexpected table fetch' }
    # #then
    assert_equal '40.00', reply.fetch(:items).first[:copy]
  end

  def test_refresh_replaces_the_table_after_user_interval
    # #given
    File.write(File.join(@dir, 'settings.json'), JSON.generate(refreshHours: 2))
    query('1 EUR in UAH')
    next_table = JSON.generate(result: 'success', base_code: 'USD', time_last_update_unix: @now + 7200,
                               rates: { USD: 1, EUR: 0.9, UAH: 45 })
    # #when
    result = query('1 USD in UAH', now: @now + 7200) { next_table }
    # #then
    assert_equal '45.00', result.fetch(:items).first[:copy]
  end

  def test_refresh_and_offline_fallback
    # #given
    File.write(File.join(@dir, 'settings.json'), JSON.generate(refreshHours: 2))
    query('1 USD in EUR')
    # #when
    offline = query('1 EUR in UAH', now: @now + 7200) { raise IOError }
    # #then
    assert_equal [{ id: 'uah', title: '50.00 UAH', copy: '50.00', note: 'Cached 2026-12-26 · exchangerate-api.com' }],
                 offline[:items]
  end

  def test_failed_refresh_does_not_repeat_network_request_on_each_key
    # #given
    query('1 EUR in USD')
    query('1 EUR in UAH', now: @now + 86_400) { nil }
    # #when
    result = query('2 UAH in USD', now: @now + 86_410) { flunk 'retried while typing' }
    # #then
    assert_equal '0.05', result.fetch(:items).first[:copy]
  end

  def test_no_invented_rates
    # #given
    text = '1 USD in UAH'
    # #when
    reply = query(text) { 'invalid response' }
    # #then
    assert_equal 'error', reply[:kind]
  end
end
