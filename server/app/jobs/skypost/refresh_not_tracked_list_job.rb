class Skypost::RefreshNotTrackedListJob < ApplicationJob
  queue_as :default
  retry_on Net::OpenTimeout, Net::ReadTimeout, SocketError, Skypost::NotTrackedList::Unavailable,
           wait: 5.minutes, attempts: 3

  def perform
    Skypost::NotTrackedList.refresh
  end
end
