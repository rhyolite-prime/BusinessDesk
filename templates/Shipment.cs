using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.ComponentModel.DataAnnotations.Schema;
using Abp.Domain.Entities.Auditing;

namespace RhyolitePos.Models;

public class Shipment: FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
{
    public Guid OrderId { get; set; }
    
    [MaxLength(50)]
    public string CustomerName { get; set; }
    [MaxLength(15)]
    public string CustomerPhone { get; set; }
    
    public Guid DeliveryChannelId { get; set; }
    
    [MaxLength(60)]
    public string DeliveryChannelName { get; set; }
    
    public Guid DeliveryZoneId { get; set; }
    
    [MaxLength(60)]
    public string DeliveryZoneName { get; set; }
    
    public decimal DeliveryFee { get; set; }
    
    public DateTime DeliveryDate { get; set; }
    
    public bool VerifyWithDeliveryCode { get; set; }
    
    [Column(TypeName = "jsonb")] public List<ShipmentItem> Items { get; set; }
    
    [MaxLength(70)]
    public string SecondaryContactPerson { get; set; }
    public Guid PickupPointId { get; set; }
    [MaxLength(50)]
    public string PickupPointName { get; set; }
    [MaxLength(15)]
    public string DeliveryMode { get; set; }
    [MaxLength(25)]
    public string TrackingNumber { get; set; }
    [MaxLength(100)]
    public string DeliveryAddress { get; set; }
    [MaxLength(20)]
    public string ReceiptNo { get; set; }
    [MaxLength(30)]
    public string DeliveryStatus { get; set; } // in-progress, delivered, cancelled, in-transit
    [MaxLength(150)]
    public string ExtraNotes { get; set; }
    [MaxLength(50)]
    public string Country { get; set; }
    [MaxLength(50)]
    public string RegionOrState { get; set; }
    
    public int TenantId { get; set; }
}