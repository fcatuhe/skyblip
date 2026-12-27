require "test_helper"

class Skypost::IdentityDirectoryTest < ActiveSupport::TestCase
  SAMPLE_CSV = <<~CSV
    #DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED
    'I','3C6586','Cessna 172','D-EABC','','Y','Y'
    'F','3DD123','ASK-21','F-CABC','CD','Y','Y'
    'O','AABBCC','LS-8','D-1234','AB','Y','N'
    'F','112233','Discus','F-NOPE','NP','N','Y'
    'I','4CA111','PA-28','BAD/REG','','Y','Y'
    'I','4CA222','PA-28','TOOLONG99','','Y','Y'
  CSV

  test "keeps only TRACKED=Y and IDENTIFIED=Y entries with valid callsigns and binary-searches them" do
    parsed = Skypost::OgnDatabase.parse_all(SAMPLE_CSV)
    directory = Skypost::IdentityDirectory.build(parsed.fetch(:identities), generated_at: Time.utc(2026, 12, 26, 3, 15, 0))
    reloaded = Skypost::IdentityDirectory.from_binary(directory.binary)

    assert_equal 2, reloaded.count

    icao_ok = (5 << 24) | 0x3C6586
    flarm_ok = (6 << 24) | 0x3DD123
    unidentified = (7 << 24) | 0xAABBCC
    untracked = (6 << 24) | 0x112233

    result = reloaded.lookup([ icao_ok, flarm_ok, unidentified, untracked, 0x05000001 ])
    assert_equal({ "053C6586" => "D-EABC", "063DD123" => "F-CABC" }, result)
  end

  test "memoizes current by file stat and reloads when replaced or removed" do
    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-identities.bin")
      with_config(skypost_identity_directory: path) do
        assert_nil Skypost::IdentityDirectory.current

        first = Skypost::IdentityDirectory.build([ [ (5 << 24) | 0x3C6586, "D-EABC" ] ])
        Skypost::IdentityDirectory.store(first.binary)

        loaded = Skypost::IdentityDirectory.current
        assert_not_nil loaded
        assert_same loaded, Skypost::IdentityDirectory.current

        second = Skypost::IdentityDirectory.build([ [ (6 << 24) | 0x3DD123, "F-CABC" ] ])
        Skypost::IdentityDirectory.store(second.binary)

        reloaded = Skypost::IdentityDirectory.current
        assert_not_same loaded, reloaded
        assert_equal({ "063DD123" => "F-CABC" }, reloaded.lookup([ (6 << 24) | 0x3DD123 ]))

        File.delete(path)
        assert_nil Skypost::IdentityDirectory.current
      end
    end
  end
end
