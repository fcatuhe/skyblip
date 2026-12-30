require "test_helper"
require "fugit"

class Skypost::NotTrackedListTest < ActiveSupport::TestCase
  SAMPLE_CSV = <<~CSV
    #DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED
    'O','AABBCC','LS-8','D-1234','AB','N','Y'
    'F','3DD123','ASK-21','F-CABC','CD','N','Y'
    'I','3C6586','Cessna 172','D-EABC','','N','Y'
    'F','3DD123','ASK-21','F-CABC','CD','N','Y'
    'I','4CA111','PA-28','EI-ABC','','Y','Y'
    'F','112233','Discus','F-CXYZ','XY','Y','N'
    'O','000001','Duo Discus','D-9999','DD','N','N'
    'X','ABCDEF','Unknown','N-0001','','N','N'
  CSV

  test "parses OGN DDB CSV, keeps only TRACKED=N entries, maps AMT types, deduplicates, and packs strictly ascending SKPN v1 binary with Ed25519 signature" do
    generated_at = Time.utc(2026, 12, 25, 3, 15, 0)
    list = Skypost::NotTrackedList.build(SAMPLE_CSV, generated_at:)

    expected_entries = [
      (5 << 24) | 0x3C6586,
      (6 << 24) | 0x3DD123,
      (7 << 24) | 0x000001,
      (7 << 24) | 0xAABBCC
    ]

    assert_equal expected_entries, list.entries
    assert_equal 4, list.count
    assert_equal 16 + 4 * 4 + 64, list.binary.bytesize
    assert_equal Encoding::BINARY, list.binary.encoding

    magic, version, pad1, pad2, pad3, timestamp, count, pad4, pad5 = list.binary.byteslice(0, 16).unpack("a4C4VvC2")
    assert_equal "SKPN", magic
    assert_equal 1, version
    assert_equal [ 0, 0, 0 ], [ pad1, pad2, pad3 ]
    assert_equal generated_at.to_i, timestamp
    assert_equal 4, count
    assert_equal [ 0, 0 ], [ pad4, pad5 ]
    assert_equal expected_entries, list.binary.byteslice(16, 16).unpack("V*")

    assert list.verified_by?(Identity::ServerKey.current.public_key)
    assert_equal Identity::ServerKey.current.signature_for(list.payload), list.signature.unpack1("H*")

    reloaded = Skypost::NotTrackedList.from_binary(list.binary)
    assert_equal list.entries, reloaded.entries
    assert_equal generated_at, reloaded.generated_at
    assert reloaded.verified_by?(Identity::ServerKey.current.public_key)
  end

  test "handles unquoted, double-quoted, and apostrophe-in-model OGN DDB lines" do
    csv = <<~CSV
      #DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED
      I,3C6586,Cessna 172,D-EABC,,N,Y
      "F","3DD123","LS-8, 18m","D-1234","AB","N","Y"
      'O','123456','Jodel D112 'Club'','F-ABCD','AB','N','Y'
    CSV

    entries = Skypost::NotTrackedList.parse_csv(csv)

    assert_equal [ (5 << 24) | 0x3C6586, (6 << 24) | 0x3DD123, (7 << 24) | 0x123456 ], entries
  end

  test "refuses HTML error pages, blank responses, header-only CSV, and malformed rows" do
    bad_inputs = [
      "",
      "   \n  ",
      "<!DOCTYPE html><html><body>502 Bad Gateway</body></html>",
      "<html><head><title>Error</title></head></html>",
      "#DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED\n",
      "not,a,valid,header\nfoo,bar,baz,qux\n",
      "#DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED\n'F','NOTHEX','LS-8','D-1234','AB','N','Y'\n",
      "#DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED\n'F','3DD123','LS-8','D-1234','AB','MAYBE','Y'\n"
    ]

    bad_inputs.each do |input|
      assert_raises(Skypost::NotTrackedList::InvalidSource, input.inspect) do
        Skypost::NotTrackedList.build(input)
      end
    end
  end

  test "refuses a drop below 50 percent of the previous valid list and keeps serving the previous list on disk" do
    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-not-tracked.bin")
      identities_path = File.join(dir, "skypost-identities.bin")
      with_config(skypost_not_tracked_list: path, skypost_identity_directory: identities_path) do
        initial_csv = csv_with_not_tracked(10)
        stub_request(:get, Skypost::NotTrackedList::SOURCE_URL).to_return(status: 200, body: initial_csv)
        first = Skypost::NotTrackedList.refresh
        assert_equal 10, first.count
        assert_equal first.binary, Skypost::NotTrackedList.current.binary

        stub_request(:get, Skypost::NotTrackedList::SOURCE_URL).to_return(status: 200, body: csv_with_not_tracked(4))
        assert_raises(Skypost::NotTrackedList::InvalidSource) { Skypost::NotTrackedList.refresh }
        assert_equal first.binary, Skypost::NotTrackedList.current.binary

        stub_request(:get, Skypost::NotTrackedList::SOURCE_URL).to_return(status: 200, body: "<html>503 Service Unavailable</html>")
        assert_raises(Skypost::NotTrackedList::InvalidSource) { Skypost::NotTrackedList.refresh }
        assert_equal first.binary, Skypost::NotTrackedList.current.binary

        stub_request(:get, Skypost::NotTrackedList::SOURCE_URL).to_return(status: 200, body: csv_with_not_tracked(5))
        updated = Skypost::NotTrackedList.refresh
        assert_equal 5, updated.count
        assert_equal updated.binary, Skypost::NotTrackedList.current.binary
      end
    end
  end

  test "caps entries at 2048 so the binary never exceeds the firmware limit" do
    csv = csv_with_not_tracked(2100)
    list = Skypost::NotTrackedList.build(csv)

    assert_equal Skypost::NotTrackedList::MAX_ENTRIES, list.count
    assert_equal 16 + 4 * 2048 + 64, list.binary.bytesize
    assert list.verified_by?(Identity::ServerKey.current.public_key)
  end

  test "refresh job refreshes the list and production schedules it daily" do
    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-not-tracked.bin")
      identities_path = File.join(dir, "skypost-identities.bin")
      with_config(skypost_not_tracked_list: path, skypost_identity_directory: identities_path) do
        stub_request(:get, Skypost::NotTrackedList::SOURCE_URL).to_return(status: 200, body: SAMPLE_CSV)

        Skypost::RefreshNotTrackedListJob.perform_now

        current = Skypost::NotTrackedList.current
        assert_not_nil current
        assert_equal 4, current.count
        assert current.verified_by?(Identity::ServerKey.current.public_key)

        directory = Skypost::IdentityDirectory.current
        assert_not_nil directory
        assert_equal({ "054CA111" => "EI-ABC" }, directory.lookup([ (5 << 24) | 0x4CA111, (6 << 24) | 0x112233 ]))
      end
    end

    recurring = YAML.safe_load(ERB.new(Rails.root.join("config/recurring.yml").read).result).fetch("production")
    task = recurring.fetch("refresh_skypost_not_tracked_list")
    assert_equal "Skypost::RefreshNotTrackedListJob", task.fetch("class")
    assert Fugit.parse(task.fetch("schedule")), "Expected a valid schedule"
  end

  test "memoizes current by file stat and reloads when replaced or removed" do
    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-not-tracked.bin")
      with_config(skypost_not_tracked_list: path) do
        assert_nil Skypost::NotTrackedList.current

        first = Skypost::NotTrackedList.build(csv_with_not_tracked(2))
        Skypost::NotTrackedList.store(first.binary)

        loaded = Skypost::NotTrackedList.current
        assert_not_nil loaded
        assert_same loaded, Skypost::NotTrackedList.current

        second = Skypost::NotTrackedList.build(csv_with_not_tracked(3))
        Skypost::NotTrackedList.store(second.binary)

        reloaded = Skypost::NotTrackedList.current
        assert_not_same loaded, reloaded
        assert_equal 3, reloaded.count

        File.delete(path)
        assert_nil Skypost::NotTrackedList.current
      end
    end
  end

  private
    def csv_with_not_tracked(count)
      header = "#DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED\n"
      rows = (1..count).map { |index| format("'F','%06X','LS-8','D-%04d','AB','N','Y'\n", index, index) }
      header + rows.join
    end
end
