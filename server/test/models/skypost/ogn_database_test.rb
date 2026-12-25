require "test_helper"

class Skypost::OgnDatabaseTest < ActiveSupport::TestCase
  test "parses single-quoted, double-quoted, and unquoted OGN DDB lines into sorted unique entries" do
    csv = <<~CSV
      #DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED
      I,3C6586,Cessna 172,D-EABC,,N,Y
      "F","3DD123","LS-8, 18m","D-1234","AB","N","Y"
      'O','123456','Jodel D112 'Club'','F-ABCD','AB','N','Y'
      'F','3DD123','ASK-21','F-CABC','CD','N','Y'
      'I','4CA111','PA-28','EI-ABC','','Y','Y'
    CSV

    assert_equal [ (5 << 24) | 0x3C6586, (6 << 24) | 0x3DD123, (7 << 24) | 0x123456 ],
      Skypost::OgnDatabase.parse(csv)
  end

  test "rejects blank, HTML, headerless, and unterminated-quote responses" do
    bad_inputs = [
      "",
      "<html><body>503</body></html>",
      "#DEVICE_TYPE,DEVICE_ID,TRACKED\n",
      "#DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,TRACKED\n\"F\",\"3DD123\",\"LS-8,N\n"
    ]

    bad_inputs.each do |input|
      assert_raises(Skypost::OgnDatabase::InvalidSource, input.inspect) do
        Skypost::OgnDatabase.parse(input)
      end
    end
  end

  test "refuses non-OGN destinations before issuing HTTP requests" do
    assert_raises(Skypost::OgnDatabase::Unavailable) do
      Skypost::OgnDatabase.fetch_not_tracked(url: "https://example.com/ddb.csv")
    end
  end
end
